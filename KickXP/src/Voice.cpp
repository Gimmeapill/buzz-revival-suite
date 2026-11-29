#include "Voice.h"
#include <cmath>
#include <iostream>

namespace KickXP {

std::vector<float> Voice::thumpData;
bool Voice::thumpInitialized = false;

void Voice::initThump() {
  if (thumpInitialized)
    return;
  thumpData.resize(1024);
  for (int i = 0; i < 1024; i++) {
    thumpData[i] = float(sin(1.37 * i + 0.1337 * (1024 - i) * sin(1.1 * i)) *
                         pow(1.0 / 256.0, i / 1024.0));
  }
  thumpInitialized = true;
}

void Parameters::update(float sampleRate) {
  // Ported from TickTrack logic
  startFrqHz = (float)(33.0 * pow(128, startFreq / 240.0));
  endFrqHz = (float)(33.0 * pow(16, endFreq / 240.0));

  // (1.0/400.0)*(44100.0/SampleRate) -> normalized to sample rate
  // tdecay val / 240.0 * (1/400) * (44100/sr)
  // Actually, DoWork uses ThisToneDecay directly as a multiplier for EnvPhase?
  // Let's trace DoWork:
  // double EnvPoint=trk->EnvPhase*trk->ThisTDecay;
  // TickTrack: pt->TDecay =
  // (float)(ptval->tdecay/240.0)*((1.0/400.0)*(44100.0/pMasterInfo->SamplesPerSec));
  // So TDecay is a step size per sample?
  // EnvPhase is incremented by 1 per sample.
  toneDecayRate =
      (float)(toneDecay / 240.0) * (1.0f / 400.0f) * (44100.0f / sampleRate);

  // DecTime (Sustain Time in samples)
  // Extended range for House music (User request)
  // Original was / 240.0f. Halving the divisor doubles the time.
  decTimeSamples = (float)decTime * sampleRate / 120.0f; // EXTENDED RANGE

  // RelSlope
  // pt->RSlope =
  // (float)pow(20,ptval->rslope/240.0-1)*25/pMasterInfo->SamplesPerSec;
  relSlopeRate = (float)pow(20, relSlope / 240.0 - 1) * 25.0f / sampleRate;

  // BDecay
  bDecayRate = (float)(bDecay / 240.0);

  // CDecay
  cDecayRate = (float)(cDecay / 240.0);

  clickAmountNorm = (float)(clickAmt / 100.0);
  buzzAmountNorm = 3.0f * (float)(buzzAmt / 100.0);

  // Punch Implementation
  // Punch increases the impact by sharpening the attack phase of the pitch
  // envelope We map punchAmt to modulate the ToneShape and ToneDecay
  punchAmountNorm = (float)(punchAmt / 100.0);

  // Apply Punch to Tone Envelope
  // More punch = faster initial drop (higher rate) + deeper curve (higher
  // shape)
  toneShapeAmount = (float)(toneShape / 240.0);
  toneShapeAmount += punchAmountNorm * 1.0f; // Add up to 100% more shape

  // ToneDecay Rate modification by punch
  // Punch makes the drop snappier (faster), so we increase the rate
  toneDecayRate =
      (float)(toneDecay / 240.0) * (1.0f / 400.0f) * (44100.0f / sampleRate);
  toneDecayRate *=
      (1.0f + punchAmountNorm * 0.5f); // 50% faster drop at max punch
}

Voice::Voice() { initThump(); }

void Voice::setSampleRate(float sr) {
  sampleRate = sr;
  inverseSampleRate = 1.0f / sr;
  // Note: parameters need to be updated if sample rate changes?
  // Yes, but triggered voices snapshot their parameters.
  // Active voice parameters are snapshotted.
}

void Voice::trigger(int note, float velocity, const Parameters &params) {
  // Pitch Tracking Calculation
  // Base frequency for the note
  float noteFreq = 440.0f * powf(2.0f, (note - 69) / 12.0f);

  // Pitch Limit (still useful as a floor)
  pitchLimit = noteFreq;

  // Calculate Frequencies Scaled by Note
  // tailored to keep the relative sweep character but follow the key.
  // Assuming 55Hz (A1) is the reference "center" for the original values.
  float pitchScale = noteFreq / 55.0f;

  thisStartFrq = params.startFrqHz * pitchScale;
  thisEndFrq = params.endFrqHz * pitchScale;

  // Fixed Defaults for Internal Parameters (Simplified User Interface)
  // "Punchy" settings
  thisToneDecay =
      params.toneDecayRate; // Controlled by a hidden fixed param or mapped?
  // Let's make ToneDecay fixed to a snappy value if not exposed?
  // Or maybe map "Punch" to ToneDecay?
  // User asked for "Decay, Punch". Punch usually implies the transient.
  // Let's keep ToneDecay proportional to startFreq or fixed helpful value.
  // Original default ToneDecay=120 -> nice drop.
  // Let's use the params value but initialized to a good default if we hide it?
  // Actually, let's keep using the params struct values, but we will have
  // mostly constant values coming from the Plugin for hidden ones.

  thisToneDecay = params.toneDecayRate;
  thisToneShape = params.toneShapeAmount;

  thisDecSlope = params.decSlopeRate;
  thisDecTime = params.decTimeSamples; // Mapped to "Decay"
  thisRelSlope = params.relSlopeRate;

  thisBDecay = params.bDecayRate;
  thisCDecay = params.cDecayRate;

  // Volume
  curVolume = velocity * (params.volume / 128.0f);

  // Reset State
  antiClick = amp;
  envPhase = 0.0;
  oscPhase = params.clickAmountNorm; // jitter phase ~ Click

  age = 0;
  amp = 1.0f;
  decAmp = thisDecSlope;

  xSin = sin(2.0 * 3.14159265 * oscPhase);
  xCos = cos(2.0 * 3.14159265 * oscPhase);

  // Initial Amp Multipliers
  bAmp = params.buzzAmountNorm;
  cAmp = params.clickAmountNorm;

  // Recalculate multipliers
  // Recalculate multipliers
  mulBAmp = powf(1.0f / 256.0f, thisBDecay * (10.0f * inverseSampleRate));
  mulCAmp = powf(1.0f / 256.0f, thisCDecay * (10.0f * inverseSampleRate));

  // Initialize Punch Envelope
  // Add up to 1000Hz spike (User requested limit to avoid "bleep")
  punchFrq = params.punchAmountNorm * 1000.0f;
  // Fast decay (approx 20-30ms?)
  // Decay factor per sample.
  // 0.001 per 100 samples?
  // Let's use a standard fast envelope coeff
  // 50Hz cutoff envelope -> 20ms
  // exp(-1 / (0.02 * SR))
  mulPunch = exp(-1.0f / (0.015f * sampleRate)); // 15ms decay for punch
}

void Voice::release() {
  // Note Off handling
  // In KickXP, Note Off triggers release phase IF EnvPhase < SustainTime
  if (envPhase < thisDecTime) {
    // Jump to Release
    // "pt->ThisDTime=pt->EnvPhase;"
    // "DecAmp=trk->ThisRSlope;"
    // "Amp=(float)(1-DecAmp*trk->ThisDTime);" -> wait, this recalculates Amp
    // based on jump? Actually, logic in DoWork handles the switch based on
    // EnvPhase. If we reduce ThisDTime to current EnvPhase, it will switch to
    // Release immediately.
    thisDecTime = envPhase;

    // Recalculate decAmp (slope) for Release phase is done inside Process
    // usually? DoWork: if (trk->EnvPhase < trk->ThisDTime) ... else ... So by
    // shortening ThisDTime, next DoWork loop will enter the 'else' block.
  }
}

void Voice::process(float *left, float *right, int numSamples) {
  if (amp <= 0.00001f && curVolume <= 0.0f)
    return;

  for (int i = 0; i < numSamples; ++i) {
    // Envelopes and Frequency Calculation
    double envPoint = envPhase * thisToneDecay;
    double shapedPoint = pow(envPoint, (double)thisToneShape * 2.0);
    float ratio = thisEndFrq / thisStartFrq;

    // Safety: Avoid huge value if ratio > 1
    float frequency;
    // Optimization: if shapedPoint is very large and ratio > 1, result is Inf
    if (ratio > 1.0f && shapedPoint > 50.0) {
      frequency = 22000.0f; // Cap at something high
    } else {
      frequency = (float)(thisStartFrq * pow((double)ratio, shapedPoint));
    }

    // Additive Punch
    frequency += punchFrq;
    punchFrq *= mulPunch;
    // Denormal fix for punch
    if (punchFrq < 0.1f)
      punchFrq = 0.0f;

    // Original logic: kill voice if freq gets too high
    if (std::isnan(frequency) || std::isinf(frequency) ||
        frequency > 10000.0f) {
      frequency = 10000.0f;
      envPhase = 1000000.0; // Force envelope end/release
    }
    if (frequency < pitchLimit)
      frequency = pitchLimit;

    // Amplitude Envelope Logic
    if (envPhase < thisDecTime) {
      decAmp = thisDecSlope;
    } else {
      decAmp = thisRelSlope;
    }

    // Apply amplitude decay
    amp -= decAmp;
    if (amp < 0.0f)
      amp = 0.0f;

    // B/C Envelopes
    bAmp *= mulBAmp;
    cAmp *= mulCAmp;
    antiClick *= 0.98f;

    // Optimizer: Prevent denormals
    if (bAmp < 1e-20f)
      bAmp = 0.0f;
    if (cAmp < 1e-20f)
      cAmp = 0.0f;

    // Oscillator
    double phaseInc = 2.0 * 3.14159265359 * frequency * inverseSampleRate;
    double dxSin = sin(phaseInc);
    double dxCos = cos(phaseInc);

    // Rotate vector
    double xSin2 = xSin * dxCos + xCos * dxSin;
    double xCos2 = xCos * dxCos - xSin * dxSin;
    xSin = xSin2;
    xCos = xCos2;

    // Normalize rotation to prevent blowout over time
    // (Approximation: 1.5 - 0.5 * (x^2 + y^2) scales towards unit circle)
    double magSq = xSin * xSin + xCos * xCos;
    if (magSq > 1e-10) {
      double scale = 1.5 - 0.5 * magSq;
      xSin *= scale;
      xCos *= scale;
    }

    oscPhase += frequency * inverseSampleRate;
    if (oscPhase >= 1.0)
      oscPhase -= 1.0;

    // Output Calculation
    float signal = antiClick + amp * curVolume * (float)xSin;

    // Buzz Logic
    if (bAmp > 0.01f && xSin > 0.0) {
      float D = amp * curVolume * bAmp * (float)xSin * (float)xCos;
      signal -= D;
    }

    // Click/Punch Thump
    if (amp > 0.1f && cAmp > 0.001f && age < 1024) {
      // Access check
      if (age >= 0 && age < (int)thumpData.size()) {
        float thump = amp * curVolume * cAmp * thumpData[age];
        signal += thump;
      }
    }

    // Final Sanity Check before output
    if (std::isnan(signal) || std::isinf(signal)) {
      signal = 0.0f;
      // Maybe reset state to recover?
      xSin = 0.0;
      xCos = 1.0;
      amp = 0.0f;
    }

    // Store to output
    left[i] += signal;
    right[i] += signal; // Mono to Stereo

    envPhase += 1.0;
    age++;
  }
}

} // namespace KickXP
