#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace WoodOne {

struct WoodParams {
  int noisePulse = 127;    // 0..254 (0=Noise, 254=Pulse)
  int noiseTime = 16;      // 0..254 (Exciter duration)
  int pulseColor = 127;    // 0..254 (Exciter brightness)
  int evenOdd = 127;       // 0..254 (Pick position / harmonic balance)
  int inharmonicity = 0;   // 0..254 (Allpass dispersion / piano stiffness)
  int damping = 127;       // 0..254 (Loop lowpass damping)
  int brightness = 127;    // 0..254 (Tone brightness)
  int resonatorF = 127;    // 0..254 (Body resonator frequency)
  int resonatorQ = 127;    // 0..254 (Body resonator Q)
  int resonatorG = 127;    // 0..254 (Body resonator gain, 127=0dB)
  int decay = 127;         // 0..254 (String decay time)
  int release = 80;        // 0..254 (Note-off release damping)
  int buzzMode = 1;        // 0=MIDI, 1=Buzz (Ignore NoteOff)
  int maxVoices = 4;       // 1..8
};

class Voice {
public:
  Voice();
  void Init(float sampleRate);
  void Reset();
  void Trigger(int note, float velocity, const WoodParams &params);
  void Release();
  bool IsActive() const { return active; }
  float GetEnergy() const { return energy; }

  void Process(float *left, float *right, int numSamples, const WoodParams &params);

  int midiNote = -1;

private:
  float sampleRate = 44100.0f;
  bool active = false;
  bool released = false;
  float velocity = 1.0f;
  float freq = 110.0f;
  float energy = 0.0f;

  // Exciter state
  int exciterPos = 0;
  int exciterLen = 0;
  float exciterLp = 0.0f;
  std::vector<float> pickBuf;
  int pickIdx = 0;
  uint32_t rngState = 0x12345678u;

  // Waveguide delay line (supports down to ~16 Hz at 192 kHz)
  static constexpr int kMaxDelay = 16384;
  std::vector<float> delayLine;
  int writeIdx = 0;
  float delaySamples = 400.0f;

  // Loop filters (damping LP, 2x dispersion AP, DC blocker)
  float dampState = 0.0f;
  float apX1 = 0.0f, apY1 = 0.0f;
  float apX2 = 0.0f, apY2 = 0.0f;
  float dcX1 = 0.0f, dcY1 = 0.0f;
  float brightLp = 0.0f;

  // Body resonator peaking biquad
  float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
  float rx1 = 0.0f, rx2 = 0.0f, ry1 = 0.0f, ry2 = 0.0f;

  // Release envelope
  float relGain = 1.0f;
  int silentCount = 0;

  inline float nextNoise();
  void updateResonator(const WoodParams &params);
};

} // namespace WoodOne
