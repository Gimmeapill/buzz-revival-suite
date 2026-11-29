#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace KickXP {

struct Parameters {
  float volume = 160.0f;    // 0-255
  float startFreq = 100.0f; // Adjusted default
  float endFreq = 35.0f;    // Deep bottom
  float toneDecay = 80.0f;  // Slower drop = More body/bass
  float toneShape = 80.0f;
  float decSlope = 120.0f;
  float decTime = 150.0f; // Adjusted default
  float relSlope = 160.0f;
  float bDecay = 50.0f;
  float cDecay = 40.0f;
  float clickAmt = 0.0f; // Adjusted default
  float buzzAmt = 0.0f;
  float punchAmt = 5.0f; // Adjusted default

  // Calculated values
  float startFrqHz;
  float endFrqHz;
  float toneDecayRate;
  float toneShapeAmount;
  float decSlopeRate;
  float decTimeSamples;
  float relSlopeRate;
  float bDecayRate;
  float cDecayRate;
  float clickAmountNorm;
  float buzzAmountNorm;
  float punchAmountNorm;

  void update(float sampleRate);
};

class Voice {
public:
  Voice();
  void setSampleRate(float sampleRate);
  void trigger(int note, float velocity, const Parameters &params);
  void release();
  void process(float *left, float *right, int numSamples);
  bool isActive() const { return amp > 0.00001f; }

private:
  float sampleRate = 44100.0f;
  float inverseSampleRate = 1.0f / 44100.0f;

  // State
  double oscPhase = 0.0;
  double envPhase = 0.0;

  // Envelope / Osc State
  float amp = 0.0f;
  float decAmp = 0.0f;
  float bAmp = 0.0f;
  float cAmp = 0.0f;
  float mulBAmp = 0.0f;
  float mulCAmp = 0.0f;
  float antiClick = 0.0f;

  // New Independent Punch Logic
  float punchFrq = 0.0f; // Current punch freq offset
  float mulPunch = 0.0f; // Per-sample multiplier

  // Note State
  float pitchLimit = 0.0f; // Floor frequency from Note
  float curVolume = 1.0f;

  // Snapshot of parameters at trigger time
  float thisStartFrq = 0.0f;
  float thisEndFrq = 0.0f;
  float thisToneDecay = 0.0f;
  float thisToneShape = 0.0f;
  float thisDecSlope = 0.0f;
  float thisDecTime = 0.0f;
  float thisRelSlope = 0.0f;
  float thisBDecay = 0.0f;
  float thisCDecay = 0.0f;

  // Optimization
  double xSin = 0.0;
  double xCos = 1.0;

  int age = 0;

  static std::vector<float> thumpData;
  static bool thumpInitialized;
  static void initThump();
};

} // namespace KickXP
