#include "Voice.h"
#include <algorithm>
#include <cmath>

namespace PrimiFun {

CBandlimitedTable Voice::sharedSawTable;
bool Voice::tableInitialized = false;

void Voice::EnsureTable() {
  if (!tableInitialized) {
    sharedSawTable.GenerateSaw();
    tableInitialized = true;
  }
}

Voice::Voice() : sampleRate(44100.0f), midiNote(-1), velocity(0.0f) {
  rtAttack = 10.0;
  rtDecay = 500.0;
  rtRelease = 1000.0;
  rtSustain = 0.0;
  rtAmplitude = 1.0;
  fEnvMod = 0.5;
  EnsureTable();
}

void Voice::Init(float sr) {
  sampleRate = sr;
  cPulse.Init(sr, sharedSawTable.data.data());
  cAdsr.Init(sr);
  cFilter.Clear();
}

void Voice::UpdateAdsrFromParams(const PrimiParams &params) {
  // Geonik's exponential time scaling (ms)
  rtAttack = pow(10.0, (double)std::clamp(params.attack, 0, 120) * (1.0 / 20.0));
  rtDecay = pow(10.0, (double)std::clamp(params.decay, 0, 120) * (1.0 / 20.0));
  rtRelease = pow(10.0, (double)std::clamp(params.release, 0, 120) * (1.0 / 33.0));
  rtSustain = (1.0 / 128.0) * (double)std::clamp(params.sustain, 0, 128);
  cAdsr.SetAdsr(rtAttack, rtDecay, rtSustain, rtRelease);
}

void Voice::Trigger(int note, float vel, const PrimiParams &params) {
  midiNote = note;
  velocity = vel;

  // In Buzz, PrimiFun Default Volume = 128 -> full amplitude 1.0 into saturator.
  // In standard MIDI mode, respect velocity linearly.
  if (params.buzzMode) {
    rtAmplitude = 1.0;
  } else {
    rtAmplitude = std::clamp((double)vel, 0.05, 1.0);
  }

  UpdateAdsrFromParams(params);
  cAdsr.NoteOn(rtAmplitude);

  // Buzz C-4 = MIDI 48 = 261.6256 Hz -> matches Buzz's NoteFreqs[0]=130.8127 * 2^octave
  // Wait: standard MIDI A4 (69) = 440 Hz -> C4 (60) = 261.63 Hz, C3 (48) = 130.81 Hz.
  // Our DAWproject exported Buzz E-2 (0x25) as MIDI 28 (E1), so MIDI 48 = Buzz C-4 (261.63 Hz) or C-3 (130.81 Hz).
  // Standard MIDI tuning (440 * 2^((note-69)/12)) matches KickXP.clap and 3o3 Surge XT!
  double freq = 440.0 * pow(2.0, (double)(note - 69) / 12.0);
  cPulse.SetFrequency(freq);
  cPulse.fPos = 0.0;
  double pw = (double)std::clamp(params.pwidth, 0, 128) * (1.0 / 256.0);
  cPulse.SetPWidth(pw);
  cPulse.Update();

  cFilter.Clear();
}

void Voice::Release() { cAdsr.NoteOff(); }

void Voice::Kill() {
  cAdsr.Stop();
  midiNote = -1;
}

bool Voice::IsActive() const { return cAdsr.IsPlaying(); }

void Voice::Process(double *busOut, int numSamples, const PrimiParams &params) {
  double masterVol = (double)std::clamp(params.volume, 0, 128) / 128.0;
  double pw = (double)std::clamp(params.pwidth, 0, 128) * (1.0 / 256.0);
  cPulse.SetPWidth(pw);
  cPulse.Update();

  // Sample-rate-invariant Chamberlin SVF cutoff scaling (calibrated to Buzz 44.1 kHz!)
  double srScale = 44100.0 / (double)sampleRate;
  double fe = ((double)std::clamp(params.fenv, 0, 128) * (1.0 / 128.0)) * srScale;
  // Geonik's exact resonance mapping: 128 -> q = 1/129 = 0.00775 (self-oscillation!)
  double q = 1.0 - (double)std::clamp(params.fres, 0, 128) * (1.0 / 129.0);

  double a = rtAmplitude * masterVol;
  double L = cFilter.fLowpass;
  double B = cFilter.fBandpass;
  double H = cFilter.fHighpass;

  for (int i = 0; i < numSamples; ++i) {
    // Single Work() call per sample (fixed double-GetStep bug!)
    double vol = cAdsr.Work();
    double sample = cPulse.GetSample();

    // Cutoff follows envelope amplitude, clamped safely below Chamberlin stability limit
    double t = std::min(vol * fe, 1.85);

    L += t * B;
    H = sample - L - q * B;
    B += t * H;

    // Soft safety guard against numerical blowup during extreme self-oscillation
    if (L > 1.0e6) L = 1.0e6;
    else if (L < -1.0e6) L = -1.0e6;
    if (B > 1.0e6) B = 1.0e6;
    else if (B < -1.0e6) B = -1.0e6;

    // Accumulate raw Buzz-scale signal into polyphonic bus (saturated in Plugin::process)
    busOut[i] += L * a * vol;
  }

  cFilter.fLowpass = L;
  cFilter.fBandpass = B;
  cFilter.fHighpass = H;

  if (!cAdsr.IsPlaying() && cAdsr.fVolume < 0.0001) {
    midiNote = -1;
  }
}

} // namespace PrimiFun
