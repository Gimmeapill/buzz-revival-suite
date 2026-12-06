#pragma once
#include "dspchips/DSPChips.h"
#include <vector>

namespace Infector {

struct InfectParams {
  int waveformA = 3;
  int pwmRateA = 80;
  int pwmRangeA = 100;
  int pwOffsetA = 180;
  int waveformB = 3;
  int pwmRateB = 80;
  int pwmRangeB = 180;
  int pwOffsetB = 120;

  int transpose = 48; // 0..72 (48 = 0 semitones in Infector)
  int detune = 8;     // 0..240
  int oscMix = 60;    // 0..240 (0=Osc1 only, 240=Osc2 only)

  int subOscWave = 1; // 0..20
  int subOscVol = 240;

  int glide = 0;      // 0..240
  int pbRange = 2;

  int filterType = 1;       // 0..17
  int filterCutoff = 60;    // 0..240
  int filterResonance = 0;  // 0..240
  int filterModulation = 200; // 0..240 (120 = 0, >120 positive, <120 negative)
  int filterAttack = 50;
  int filterDecay = 80;
  int filterSustain = 40;
  int filterRelease = 10;
  int filterShape = 100;
  int filterInertia = 90;
  int filterKeyTrack = 180; // 0..240 (120 = 0)

  int lfo1Rate = 80;
  int lfo1Amount1 = 140; // -> Cutoff (120 = 0)
  int lfo1Amount2 = 120; // -> EnvMod (120 = 0)
  int lfo1Shape = 0;

  int lfo2Rate = 80;
  int lfo2Amount1 = 120; // -> Cutoff (120 = 0)
  int lfo2Amount2 = 120; // -> Res (120 = 0)
  int lfo2Shape = 0;

  int ampAttack = 40;
  int ampDecay = 40;
  int ampSustain = 180;
  int ampRelease = 20;
  int lfoMode = 0; // Mode Flags 0..127
  int buzzMode = 1; // 1 = Ignore MIDI NoteOff (Buzz 1-track hold behavior)
  int maxVoices = 1; // 1..8 (Buzz Infector 1 track = mono by default)
};

class SimpleEnv {
public:
  enum State { kAttack = 0, kDecay, kSustain, kRelease, kIdle };
  State state = kIdle;
  float value = 0.0f;

  void reset() { state = kIdle; value = 0.0f; }
  void trigger() { state = kAttack; }
  void release() { if (state != kIdle) state = kRelease; }
  bool isActive() const { return state != kIdle; }

  float process(float sr, int atkParam, int decParam, int susParam, int relParam) {
    if (state == kIdle) return 0.0f;
    // FSM Infector exponential time curve: 0 -> ~1.5 ms, 240 -> ~6.0 s
    auto paramToRate = [&](int p) -> float {
      float sec = 0.0015f * std::pow(4000.0f, std::clamp(p, 0, 240) / 240.0f);
      return 1.0f / std::max(1.0f, sec * sr);
    };
    float sus = std::clamp(susParam, 0, 240) / 240.0f;

    switch (state) {
    case kAttack:
      value += paramToRate(atkParam);
      if (value >= 1.0f) {
        value = 1.0f;
        state = kDecay;
      }
      break;
    case kDecay:
      value -= paramToRate(decParam) * std::max(0.05f, value - sus + 0.05f);
      if (value <= sus + 0.0005f) {
        value = sus;
        state = (sus <= 0.001f) ? kIdle : kSustain;
      }
      break;
    case kSustain:
      value = sus;
      break;
    case kRelease:
      value -= paramToRate(relParam) * std::max(0.05f, value + 0.02f);
      if (value <= 0.0005f) {
        value = 0.0f;
        state = kIdle;
      }
      break;
    default:
      break;
    }
    return value;
  }
};

class Voice {
public:
  Voice();

  void Init(float sampleRate);
  void Reset();
  void Trigger(int note, float velocity, const InfectParams &params);
  void Release();

  void Process(float *left, float *right, int numSamples,
               const InfectParams &params, float lfo1Value, float lfo2Value,
               float pwm1, float pwm2);

  bool IsActive() const { return ampEnv.isActive(); }

private:
  float sampleRate = 44100.0f;
  int ctrlCounter = 0;
  int ctrlInterval = 32;

  int midiNote = 48;
  float velocity = 1.0f;
  float currentPitch = 48.0f;
  float destPitch = 48.0f;

  float phase1 = 0.0f;
  float phase2 = 0.0f;
  float phaseSub = 0.0f;

  float smoothedCutoff = 60.0f;

  C6thOrderFilter filter;
  SimpleEnv ampEnv;
  SimpleEnv filtEnv;

  static float sampleTable(CBandlimitedTable *tbl, float phase, float scanRate, float pwOffset);
};

} // namespace Infector
