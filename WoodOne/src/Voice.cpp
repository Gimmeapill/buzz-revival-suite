#include "Voice.h"
#include <algorithm>
#include <cmath>

namespace WoodOne {

static constexpr float kPi = 3.14159265358979323846f;

Voice::Voice() {
  delayLine.assign(kMaxDelay, 0.0f);
  pickBuf.assign(4096, 0.0f);
  Reset();
}

void Voice::Init(float sr) {
  sampleRate = std::max(8000.0f, sr);
  Reset();
}

void Voice::Reset() {
  std::fill(delayLine.begin(), delayLine.end(), 0.0f);
  std::fill(pickBuf.begin(), pickBuf.end(), 0.0f);
  writeIdx = 0;
  pickIdx = 0;
  exciterPos = 0;
  exciterLen = 0;
  exciterLp = 0.0f;
  dampState = 0.0f;
  apX1 = apY1 = apX2 = apY2 = 0.0f;
  dcX1 = dcY1 = 0.0f;
  brightLp = 0.0f;
  rx1 = rx2 = ry1 = ry2 = 0.0f;
  relGain = 1.0f;
  energy = 0.0f;
  silentCount = 0;
  active = false;
  released = false;
  midiNote = -1;
}

inline float Voice::nextNoise() {
  // Fast xorshift32 PRNG in [-1, 1]
  uint32_t x = rngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rngState = x;
  return ((float)(x & 0xFFFFFFu) / 8388608.0f) - 1.0f;
}

void Voice::updateResonator(const WoodParams &params) {
  // Peaking EQ for woody/piano body resonance: 80 Hz .. 2400 Hz
  float fNorm = std::clamp(params.resonatorF, 0, 254) / 254.0f;
  float fc = std::min(sampleRate * 0.42f, 80.0f * std::pow(30.0f, fNorm));
  float qNorm = std::clamp(params.resonatorQ, 0, 254) / 254.0f;
  float Q = 0.7f + qNorm * qNorm * 12.0f;
  float gDb = ((std::clamp(params.resonatorG, 0, 254) - 127.0f) / 127.0f) * 18.0f;

  float A = std::pow(10.0f, gDb / 40.0f);
  float w0 = 2.0f * kPi * fc / sampleRate;
  float cosW = std::cos(w0);
  float alpha = std::sin(w0) / (2.0f * Q);

  float a0 = 1.0f + alpha / A;
  float invA0 = 1.0f / a0;
  b0 = (1.0f + alpha * A) * invA0;
  b1 = (-2.0f * cosW) * invA0;
  b2 = (1.0f - alpha * A) * invA0;
  a1 = (-2.0f * cosW) * invA0;
  a2 = (1.0f - alpha / A) * invA0;
}

void Voice::Trigger(int note, float vel, const WoodParams &params) {
  midiNote = note;
  velocity = params.buzzMode ? 1.0f : std::clamp(vel, 0.05f, 1.0f);
  freq = 440.0f * std::pow(2.0f, (float)(note - 69) / 12.0f);
  freq = std::clamp(freq, 20.0f, sampleRate * 0.25f);

  // Clear waveguide cleanly on fresh trigger
  std::fill(delayLine.begin(), delayLine.end(), 0.0f);
  std::fill(pickBuf.begin(), pickBuf.end(), 0.0f);
  writeIdx = 0;
  pickIdx = 0;
  dampState = 0.0f;
  apX1 = apY1 = apX2 = apY2 = 0.0f;
  dcX1 = dcY1 = 0.0f;
  brightLp = 0.0f;
  rx1 = rx2 = ry1 = ry2 = 0.0f;

  // Exciter length: 1.5 ms .. 40 ms based on Noise Time
  float ntNorm = std::clamp(params.noiseTime, 0, 254) / 254.0f;
  float excSec = 0.0015f + ntNorm * ntNorm * 0.038f;
  exciterLen = std::max(8, (int)(excSec * sampleRate));
  exciterPos = 0;
  exciterLp = 0.0f;

  // Delay length (subtract ~0.5 sample for loop LP group delay)
  delaySamples = std::clamp(sampleRate / freq - 0.5f, 4.0f, (float)(kMaxDelay - 4));

  relGain = 1.0f;
  energy = 1.0f;
  silentCount = 0;
  released = false;
  active = true;
  rngState = 0x9E3779B9u ^ (uint32_t)(note * 2654435761u);

  updateResonator(params);
}

void Voice::Release() { released = true; }

void Voice::Process(float *left, float *right, int numSamples, const WoodParams &params) {
  if (!active) return;

  updateResonator(params);

  // Exciter parameters
  float pulseMix = std::clamp(params.noisePulse, 0, 254) / 254.0f;
  float colorNorm = std::clamp(params.pulseColor, 0, 254) / 254.0f;
  float excCutHz = 250.0f * std::pow(55.0f, colorNorm); // 250 Hz .. 13.7 kHz
  float excAlpha = 1.0f - std::exp(-2.0f * kPi * excCutHz / sampleRate);

  // Pick position comb delay (Even/Odd harmonic balance: 0.05..0.5 of string period)
  float eoNorm = std::clamp(params.evenOdd, 0, 254) / 254.0f;
  int pickDelay = std::clamp((int)(delaySamples * (0.05f + 0.45f * eoNorm)), 1, (int)pickBuf.size() - 2);

  // Loop damping filter (sample-rate invariant!)
  // Higher Damping param = more high-frequency damping (warmer wood/bass)
  float dampNorm = std::clamp(params.damping, 0, 254) / 254.0f;
  float dampHz = 18000.0f * std::pow(0.035f, dampNorm); // 18 kHz down to ~630 Hz
  float dampAlpha = 1.0f - std::exp(-2.0f * kPi * dampHz / sampleRate);

  // Inharmonicity (2x cascaded 1st-order allpass dispersion -> piano-like stiffness!)
  float inharmNorm = std::clamp(params.inharmonicity, 0, 254) / 254.0f;
  float apCoeff = -0.65f * inharmNorm;

  // String decay time (0.12 s .. 5.5 s) -> exact per-cycle feedback gain!
  float decNorm = std::clamp(params.decay, 0, 254) / 254.0f;
  float decaySec = 0.12f * std::pow(45.0f, decNorm);
  float fbGain = std::pow(0.001f, 1.0f / std::max(1.0f, decaySec * freq));
  fbGain = std::clamp(fbGain, 0.70f, 0.9994f);

  // Brightness tilt (post-string LP)
  float brNorm = std::clamp(params.brightness, 0, 254) / 254.0f;
  float brHz = 800.0f * std::pow(22.0f, brNorm);
  float brAlpha = 1.0f - std::exp(-2.0f * kPi * brHz / sampleRate);

  // Release multiplier (when released in MIDI mode)
  float relNorm = std::clamp(params.release, 0, 254) / 254.0f;
  float relSec = 0.015f * std::pow(80.0f, relNorm);
  float relStep = std::exp(-6.9f / std::max(1.0f, relSec * sampleRate));

  const int mask = kMaxDelay - 1;
  const int pMask = (int)pickBuf.size() - 1;

  for (int i = 0; i < numSamples; ++i) {
    // 1. Exciter burst
    float exc = 0.0f;
    if (exciterPos < exciterLen) {
      float t = (float)exciterPos / (float)exciterLen;
      float env = std::sin(kPi * t); // smooth attack/decay burst
      float n = nextNoise();
      float p = (t < 0.5f) ? 1.0f : -0.5f;
      float raw = (n * (1.0f - pulseMix) + p * pulseMix) * env;
      exciterLp += excAlpha * (raw - exciterLp);

      // Pick position comb filter (Even / Odd harmonics)
      pickBuf[pickIdx] = exciterLp;
      float delayedPick = pickBuf[(pickIdx - pickDelay) & pMask];
      pickIdx = (pickIdx + 1) & pMask;
      exc = (exciterLp - 0.85f * delayedPick) * 1.4f;
      exciterPos++;
    }

    // 2. Read fractional delay from waveguide (linear interp)
    float readPos = (float)writeIdx - delaySamples;
    while (readPos < 0.0f) readPos += (float)kMaxDelay;
    int idx0 = ((int)readPos) & mask;
    int idx1 = (idx0 + 1) & mask;
    float frac = readPos - std::floor(readPos);
    float delayed = delayLine[idx0] + (delayLine[idx1] - delayLine[idx0]) * frac;

    // 3. Loop damping LP
    dampState += dampAlpha * (delayed - dampState);
    float loopSig = dampState;

    // 4. Optional allpass dispersion (piano string inharmonicity)
    if (inharmNorm > 0.005f) {
      float y1 = apCoeff * loopSig + apX1 - apCoeff * apY1;
      apX1 = loopSig; apY1 = y1;
      float y2 = apCoeff * y1 + apX2 - apCoeff * apY2;
      apX2 = y1; apY2 = y2;
      loopSig = y2;
    }

    // 5. DC blocker inside loop
    float dcOut = loopSig - dcX1 + 0.9985f * dcY1;
    dcX1 = loopSig;
    dcY1 = dcOut;

    float toWrite = exc + dcOut * fbGain;
    // Guard against blowup
    if (!std::isfinite(toWrite) || std::abs(toWrite) > 10.0f) {
      toWrite = 0.0f;
      dampState = apX1 = apY1 = apX2 = apY2 = dcX1 = dcY1 = 0.0f;
    }
    delayLine[writeIdx] = toWrite;
    writeIdx = (writeIdx + 1) & mask;

    // 6. Brightness filter + Wood Body Resonator (peaking biquad)
    brightLp += brAlpha * (toWrite - brightLp);
    float resOut = b0 * brightLp + b1 * rx1 + b2 * rx2 - a1 * ry1 - a2 * ry2;
    rx2 = rx1; rx1 = brightLp;
    ry2 = ry1; ry1 = resOut;

    if (released) {
      relGain *= relStep;
    }

    float out = std::tanh(resOut * 0.9f) * velocity * relGain * 0.75f;
    left[i] += out;
    right[i] += out;

    float absOut = std::abs(out);
    energy = energy * 0.999f + absOut * 0.001f;
    if (exciterPos >= exciterLen && absOut < 1e-5f) {
      if (++silentCount > (int)(0.15f * sampleRate)) {
        active = false;
        midiNote = -1;
        break;
      }
    } else {
      silentCount = 0;
    }
  }
}

} // namespace WoodOne
