#pragma once
#include "dsp/Adsr.h"
#include "dsp/BuzzOsc.h"
#include "dsp/Filter.h"
#include "dsp/Saturator.h"

namespace PrimiFun {

struct PrimiParams {
  int volume;    // 0..128 (Buzz default 80)
  int attack;    // 0..120 (Buzz default 20)
  int decay;     // 0..120 (Buzz default 62)
  int sustain;   // 0..128 (Buzz default 0)
  int release;   // 0..120 (Buzz default 62)
  int pwidth;    // 0..128 (Buzz default 96)
  int fenv;      // 0..128 (Buzz default 64)
  int fres;      // 0..128 (Buzz default 116)
  int buzzMode;  // 0=Standard MIDI, 1=Buzz Tracker Mode (ignore NoteOff, full drive)
  int maxVoices; // 1..8 (Buzz Dynamic Channels = 4)
};

class Voice {
public:
  Voice();
  void Init(float sampleRate);
  void Trigger(int note, float velocity, const PrimiParams &params);
  void Release();
  void Kill();
  bool IsActive() const;
  double GetAvailability() const { return cAdsr.GetAvailability(); }

  // Accumulates raw Buzz-scale audio into mono buffer (saturated at bus level)
  void Process(double *busOut, int numSamples, const PrimiParams &params);

  int midiNote;
  float velocity;

  CPwPulse cPulse;
  FilterQ cFilter;
  CAdsrEnv cAdsr;

  double rtAttack;
  double rtDecay;
  double rtRelease;
  double rtSustain;
  double rtAmplitude;
  double fEnvMod;

  float sampleRate;

private:
  static CBandlimitedTable sharedSawTable;
  static bool tableInitialized;
  static void EnsureTable();
  void UpdateAdsrFromParams(const PrimiParams &params);
};

} // namespace PrimiFun
