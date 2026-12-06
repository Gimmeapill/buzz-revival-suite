#include "Voice.h"
#include "fft.h"
#include <algorithm>
#include <cmath>

namespace Aggressor {

bool Voice::tablesInitialized = false;
std::vector<float> Voice::oscSaw;
std::vector<float> Voice::oscSqa;
std::vector<float> Voice::oscPitch;
std::vector<float> Voice::vcaTable;
std::vector<float> Voice::accTable;
std::vector<float> Voice::accLevelTable;
std::vector<float> Voice::fftTable;

inline int Voice::f2i(double d) { return (int)std::floor(d); }

inline int Voice::ilog2(float x) {
  if (x <= 0.0f)
    return 0;
  union {
    unsigned int ui;
    float d;
  } float_as_bits;
  float_as_bits.d = x;
  unsigned int exp = (float_as_bits.ui >> 23) & 0xFF;
  return int(exp) - 127;
}

inline float Voice::fscale(float x) {
  // x is normalized to 44.1 kHz Nyquist (cutFreq / 22050.0f)
  x = x * srRatio;
  if (x > 0.99f)
    x = 0.99f;
  float wynik = (((((-2.7528f * x) + 3.0429f) * x) + 1.718f) * x) - 0.9984f;
  return wynik;
}

void Voice::initTables() {
  if (tablesInitialized)
    return;

  oscSaw.resize(2048 * 10 * LEVELSPEROCTAVE);
  oscSqa.resize(2048 * 10 * LEVELSPEROCTAVE);
  oscPitch.resize(12 * 100 * 10);
  vcaTable.resize(1601);
  accTable.resize(601);
  accLevelTable.resize(12201);
  fftTable.resize(4096);

  int i, j;

  // VCA envelope table (44.1 kHz samples)
  for (i = 0; i < 200; i++)
    vcaTable[i] = 1.0f - (float)pow(((200 - i) / 200.0f), 2.0f);
  for (i = 200; i < 1200; i++)
    vcaTable[i] = (float)pow(((1200 - i) / 1000.0f), 2.0f) * 0.25f + 0.75f;
  for (i = 1200; i < 1600; i++)
    vcaTable[i] = (float)pow(((1600 - i) / 400.0f), 1.25f) * 0.75f;
  vcaTable[1600] = 0.0f;

  // VCA accent level table (44.1 kHz samples)
  for (i = 0; i < 200; i++)
    accLevelTable[i] = (1.0f - (float)pow(((200 - i) / 200.0f), 2.0f)) * 1.5f;
  for (i = 200; i < 12200; i++)
    accLevelTable[i] = (float)pow(((12200 - i) / 12000.0f), 1.0f) * 1.5f;
  accLevelTable[12200] = 0.0f;

  // VCF accent envelope table (control-rate ticks)
  for (i = 0; i < 60; i++)
    accTable[i] = 1.0f - (float)pow(((60 - i) / 60.0f), 2.0f);
  for (i = 60; i < 600; i++)
    accTable[i] = (float)pow(((600 - i) / 540.0f), 4.0f);
  accTable[600] = 0.0f;

  // Oscillator pitch table (base 44.1 kHz, scaled by srRatio at runtime)
  float baseSR = 44100.0f;
  for (i = 0; i < 120 * 100; ++i) {
    oscPitch[i] = 2048.0f * (440.0f / baseSR) *
                  (float)(pow(2.0, ((((i + 1) / 100.0) - 69.0) / 12.0)));
  }

  // Bandlimited Saw wavetables
  for (j = 0; j < 40; j++) {
    std::fill(fftTable.begin(), fftTable.end(), 0.0f);
    for (i = 1; i < 900.0f / (float)pow(2.0, (j / 4.0)); i += 1) {
      fftTable[i * 2] = 0.0f;
      fftTable[i * 2 + 1] = 1.0f / float(i);
    }
    IFFT(fftTable.data(), 2048, 1);
    for (i = 0; i < 2048; i++) {
      oscSaw[i + 2048 * j] = fftTable[i * 2];
    }
  }

  // Bandlimited 303 Square wavetables
  for (j = 0; j < 40; j++) {
    std::fill(fftTable.begin(), fftTable.end(), 0.0f);
    for (i = 1; i < 900.0f / (float)pow(2.0, (j / 4.0)); i += 2) {
      fftTable[i * 2] = 0.0f;
      fftTable[i * 2 + 1] = 1.0f / float(i);
    }
    IFFT(fftTable.data(), 2048, 1);
    for (i = 0; i < 2048; i++) {
      oscSqa[i + 2048 * j] = 0.5f * oscSaw[i + 2048 * j] + fftTable[i * 2];
    }
  }

  tablesInitialized = true;
}

Voice::Voice() {
  initTables();
  reset();
}

Voice::~Voice() {}

void Voice::setSampleRate(float sr) {
  sampleRate = std::max(8000.0f, sr);
  srRatio = 44100.0f / sampleRate;
  controlInterval = std::max(1, (int)std::lround(32.0f * (sampleRate / 44100.0f)));
}

void Voice::updateParams(const Parameters &params) { currentParams = params; }

void Voice::trigger(int note, float velocity, bool legatoSlide) {
  if (note < NOTE_MIN || note > NOTE_MAX)
    return;

  tuneLv = (float)(std::clamp(currentParams.fineTune, 0, 200) - 100);
  newNote = (float)(note * 100.0f) + tuneLv;

  // True 303 legato Slide only when previous note is still held!
  slideState = legatoSlide && (vcaPhaseF < 1600.0f);

  if (slideState) {
    // Authentic ~60ms TB-303 pitch glide computed in control-rate steps
    float slideControlSteps = std::max(1.0f, (sampleRate * 0.06f) / (float)controlInterval);
    slideNote = (newNote - oldNote) / slideControlSteps;
  } else {
    oldNote = newNote;
    slideNote = 0.0f;

    vcaPhaseF = 0.0f;
    pitchCounter = controlInterval - 1; // Force immediate control update
    envModInc = 0.0f;

    // Accent threshold: velocity >= 0.85 (MIDI ~108+; our DAWproject accents are 127 = 1.0, normal = 90 = 0.708)
    accState = (velocity >= 0.85f);
    if (accState) {
      accPhaseId = (accPhaseId % 3) + 1;
      switch (accPhaseId) {
      case 1: accPhase1 = 0; accPhaseL1F = 0.0f; break;
      case 2: accPhase2 = 0; accPhaseL2F = 0.0f; break;
      case 3: accPhase3 = 0; accPhaseL3F = 0.0f; break;
      }
    }
  }

  doNothing = false;
  gate = true;
}

void Voice::reset() {
  initTables();
  vcaPhaseF = 1600.0f;
  accPhase1 = accPhase2 = accPhase3 = 600;
  accPhaseL1F = accPhaseL2F = accPhaseL3F = 12200.0f;
  oldNote = 3600.0f;
  newNote = 3600.0f;
  slideNote = 0.0f;
  slideState = false;
  gate = false;
  doNothing = true;
  flpfOld = 0.35f;
  qLpf = 0.5f;
  envMod = 0.5f;
  envModPhaseZ = 0.0f;
  Xa = Xb = Xc = 0.0f;
  Ya = Yb = Yc = 0.0f;
  Xaz = Xbz = Xcz = 0.0f;
  Yaz = Ybz = Ycz = 0.0f;
  hXa = hXb = hYa = hYb = hYaz = hYbz = 0.0f;
}

void Voice::release() {
  gate = false;
  slideState = false;
}

void Voice::process(float *left, float *right, int numSamples) {
  if (doNothing)
    return;

  for (int i = 0; i < numSamples; ++i) {
    // --- Control Rate Updates (~0.725 ms, sample-rate invariant) ---
    if (pitchCounter >= controlInterval - 1) {
      pitchCounter = 0;

      // 1. Pitch Slide
      if (slideState && slideNote != 0.0f) {
        oldNote += slideNote;
        if ((slideNote > 0.0f && oldNote >= newNote) ||
            (slideNote < 0.0f && oldNote <= newNote)) {
          oldNote = newNote;
          slideNote = 0.0f;
        }
      } else {
        oldNote = newNote;
      }

      // 2. Fetch Pitch
      int pitchIdx = std::clamp(f2i(oldNote), 0, (int)oscPitch.size() - 1);
      oscPhaseInc = oscPitch[pitchIdx] * srRatio;

      // 3. Bandlimited Table Level
      float inc4 = oscPhaseInc * oscPhaseInc * oscPhaseInc * oscPhaseInc;
      oscLevel = std::clamp(ilog2(inc4), 0, 39);

      // 4. Smooth Parameters (exact Buzz ranges: cutoff 0..240, res/env/dec/acc 0..128)
      float targetCutoff = (float)std::clamp(currentParams.cutoff, 0, 240) / 240.0f;
      float flpfTarget = targetCutoff * targetCutoff * 0.8775f + 0.1225f;
      flpfSl = (flpfTarget - flpfOld) * 0.1f;
      flpfOld += flpfSl;

      float targetRes = (float)pow((float)std::clamp(currentParams.resonance, 0, 128) / 128.0f, 0.5f);
      qLpfSl = (targetRes - qLpf) * 0.1f;
      qLpf += qLpfSl;

      float targetEnvMod = (float)std::clamp(currentParams.envMod, 0, 128) / 128.0f;
      envModSl = (targetEnvMod - envMod) * 0.1f;
      envMod += envModSl;

      decay = (float)pow((float)std::clamp(currentParams.decay, 0, 128) / 128.0f, 0.1f) * 0.992f;
      accLevel = (float)std::clamp(currentParams.accentLevel, 0, 128) / 64.0f;
      tuneLv = (float)(std::clamp(currentParams.fineTune, 0, 200) - 100);
      amLv = (float)std::clamp(currentParams.volume, 0, 200) * 81.92f;

      // 5. Filter Envelope & Accent
      if (accState)
        envModInc += 0.125f;
      else
        envModInc += (0.125f * (1.0f - decay));

      float envModPhaseRaw = 1.0f / (1.0f + envModInc);
      envModPhase = (envModPhaseRaw * 0.965f + 0.035f) * envMod +
                    (envModPhaseRaw * 0.05f + 0.1f) * (1.0f - envMod);

      envModPhaseY = ((envModPhase - envModPhaseZ) * 0.2f) + envModPhaseZ;
      envModPhaseZ = envModPhaseY;

      float accSum = 0.0f;
      if (accPhase1 < 600) accSum += accTable[accPhase1++];
      if (accPhase2 < 600) accSum += accTable[accPhase2++];
      if (accPhase3 < 600) accSum += accTable[accPhase3++];

      // Sample-rate-invariant cutoff frequency in Hz (calibrated to 44.1 kHz Nyquist = 22050 Hz)
      float cutNorm = envModPhaseY * ((accSum * accLevel) + 1.0f) * flpfOld;
      if (cutNorm > 0.87f)
        cutNorm = 0.87f;
      cutFreq = cutNorm * 22050.0f;

      oscFreq = std::max(16.0f, oscPhaseInc * sampleRate / 2048.0f);
      if (cutFreq < oscFreq)
        cutFreq = oscFreq;

      flpf = fscale(cutFreq / 22050.0f);
      if (flpf > 0.995f)
        flpf = 0.995f;
      if (flpf < -0.998f)
        flpf = -0.998f;

      // Resonance Q polynomial (Oomek's exact original 3-pole compensation curve!)
      qDown = 1.0f - (float)pow(0.75f, cutFreq / oscFreq);

      cf = flpf + 1.0f;
      float cfPow = cf;
      qLpfH = 5.9039f - 7.0114f * cfPow;
      cfPow *= cf;
      qLpfH -= 0.416f * cfPow;
      cfPow *= cf;
      qLpfH += 10.655f * cfPow;
      cfPow *= cf;
      qLpfH -= 11.753f * cfPow;
      cfPow *= cf;
      qLpfH += 5.398f * cfPow;
      cfPow *= cf;
      qLpfH -= 0.9308f * cfPow;

      qLpfH = std::max(0.0f, qLpfH * qLpf * qDown);
    } else {
      pitchCounter++;
    }

    // --- Audio Rate ---
    oscPhase += oscPhaseInc;
    if (oscPhase >= 2048.0f)
      oscPhase -= 2048.0f;

    int oscPhaseInt0 = f2i(oscPhase) & 2047;
    int oscPhaseInt1 = (oscPhaseInt0 + 1) & 2047;
    float frac = oscPhase - (float)f2i(oscPhase);

    int tableOffset = 2048 * oscLevel;
    const float *wav = (currentParams.oscType == 1) ? oscSqa.data() : oscSaw.data();
    out = wav[tableOffset + oscPhaseInt0] * (1.0f - frac) +
          wav[tableOffset + oscPhaseInt1] * frac;

    // Sample-rate-invariant VCA envelope
    if (vcaPhaseF < 1200.0f) {
      vcaPhaseF = std::min(1200.0f, vcaPhaseF + srRatio);
    } else if (!gate && vcaPhaseF < 1600.0f && !slideState) {
      vcaPhaseF = std::min(1600.0f, vcaPhaseF + srRatio);
    }

    int vi = std::clamp((int)vcaPhaseF, 0, 1600);
    float amp = vcaTable[vi];

    // Sample-rate-invariant Accent VCA boost
    float accMod = 0.0f;
    if (accPhaseL1F < 12200.0f) {
      accMod += accLevelTable[(int)accPhaseL1F];
      accPhaseL1F = std::min(12200.0f, accPhaseL1F + srRatio);
    }
    if (accPhaseL2F < 12200.0f) {
      accMod += accLevelTable[(int)accPhaseL2F];
      accPhaseL2F = std::min(12200.0f, accPhaseL2F + srRatio);
    }
    if (accPhaseL3F < 12200.0f) {
      accMod += accLevelTable[(int)accPhaseL3F];
      accPhaseL3F = std::min(12200.0f, accPhaseL3F + srRatio);
    }

    out *= (amp + accMod * accLevel);

    // 3-Pole Resonant Lowpass VCF
    out = out * (qLpfH + 1.0f);
    out = out * amLv;
    out = out - Yc * qLpfH;

    float flpfH = (flpf + 1.0f) * 0.5f;

    Xaz = Xa; Xa = out; Yaz = Ya;
    Ya = ((Xa + Xaz) * flpfH) - (flpf * Yaz);
    out = Ya;

    Xbz = Xb; Xb = out; Ybz = Yb;
    Yb = ((Xb + Xbz) * flpfH) - (flpf * Ybz);
    out = Yb;

    Xcz = Xc; Xc = out; Ycz = Yc;
    Yc = ((Xc + Xcz) * flpfH) - (flpf * Ycz);
    out = Yc;

    if (!std::isfinite(out) || std::abs(out) > 1e8f) {
      Xa = Xb = Xc = Ya = Yb = Yc = 0.0f;
      Xaz = Xbz = Xcz = Yaz = Ybz = Ycz = 0.0f;
      hXa = hXb = hYa = hYb = hYaz = hYbz = 0.0f;
      out = 0.0f;
    }

    // Allpass Shifter + Acid Clipper
    const float hFh = -0.998f;
    hXa = out;
    hYa = hXa * hFh + hYaz;
    hYaz = hXa - hFh * hYa;
    out = hYa;

    const float clipLevel = 14.0f * 8192.0f;
    if (out < -clipLevel) out = -clipLevel;
    else if (out > clipLevel) out = clipLevel;

    hXb = out;
    hYb = hXb * hFh + hYbz;
    hYbz = hXb - hFh * hYb;
    out = hYb;

    // Normalize cleanly to CLAP ±1.0 range (hot acid level!)
    float outputSample = std::clamp(out / (12.0f * 8192.0f), -1.0f, 1.0f);

    left[i] += outputSample;
    right[i] += outputSample;
  }
}

} // namespace Aggressor
