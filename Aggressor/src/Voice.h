#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace Aggressor {

constexpr int LEVELSPEROCTAVE = 4;
constexpr int NOTE_MIN = 0;
constexpr int NOTE_MAX = 120;

struct Parameters {
  int oscType = 0;      // 0=Saw, 1=Square
  int cutoff = 160;     // 0..240 (Buzz range)
  int resonance = 96;   // 0..128 (Buzz range)
  int envMod = 128;     // 0..128 (Buzz range)
  int decay = 48;       // 0..128 (Buzz range)
  int accentLevel = 96; // 0..128 (Buzz range)
  int fineTune = 100;   // 0..200 (100 = 0 detune)
  int volume = 100;     // 0..200 (100 = unity)
};

class Voice {
public:
  Voice();
  ~Voice();

  static void initTables();

  void setSampleRate(float sr);
  void trigger(int note, float velocity, bool legatoSlide);
  void reset();
  void release();
  void process(float *left, float *right, int numSamples);
  void updateParams(const Parameters &params);

  inline int f2i(double d);
  inline int ilog2(float x);
  inline float fscale(float x);

private:
  float sampleRate = 44100.0f;
  float srRatio = 1.0f;       // 44100.0f / sampleRate
  int controlInterval = 32;   // 32 samples @ 44.1kHz (~0.725 ms)

  static bool tablesInitialized;
  static std::vector<float> oscSaw;
  static std::vector<float> oscSqa;
  static std::vector<float> oscPitch;
  static std::vector<float> vcaTable;
  static std::vector<float> accTable;
  static std::vector<float> accLevelTable;
  static std::vector<float> fftTable;

  bool slideState = false;

  float tuneLv = 0.0f;
  float amLv = 8192.0f;
  float out = 0.0f;

  float oscPhase = 0.0f;
  float oscPhaseInc = 0.0f;

  float oldNote = 0.0f;
  float newNote = 0.0f;
  float slideNote = 0.0f;

  int pitchCounter = 0;
  int oscLevel = 0;

  // Sample-rate-invariant float envelope phases
  float vcaPhaseF = 1600.0f;

  // Accent State
  int accPhase1 = 600;
  int accPhase2 = 600;
  int accPhase3 = 600;
  float accPhaseL1F = 12200.0f;
  float accPhaseL2F = 12200.0f;
  float accPhaseL3F = 12200.0f;
  float accLevel = 1.0f;
  int accPhaseId = 0;
  bool accState = false;

  // Filter State (3-pole LP)
  float flpfOld = 0.1225f;
  float flpf = 0.0f;
  float qLpf = 0.0f;
  float flpfSl = 0.0f;
  float qLpfSl = 0.0f;

  float cutFreq = 0.0f;
  float oscFreq = 0.0f;
  float qDown = 0.0f;
  float cf = 0.0f;
  float qLpfH = 0.0f;

  float Xa = 0, Xb = 0, Xc = 0;
  float Ya = 0, Yb = 0, Yc = 0;
  float Xaz = 0, Xbz = 0, Xcz = 0;
  float Yaz = 0, Ybz = 0, Ycz = 0;

  // Allpass Shifter History
  float hXa = 0, hXb = 0;
  float hYa = 0, hYb = 0;
  float hYaz = 0, hYbz = 0;

  // Envelope Mod State
  float envMod = 0.0f;
  float envModSl = 0.0f;
  float envModInc = 0.0f;
  float envModPhase = 0.0f;
  float envModPhaseY = 0.0f;
  float envModPhaseZ = 0.0f;
  float decay = 0.0f;

  bool doNothing = true;
  bool gate = false;

  Parameters currentParams;
};

} // namespace Aggressor
