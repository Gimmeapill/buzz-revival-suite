#include "Voice.h"
#include "Tables.h"
#include <algorithm>
#include <cmath>

namespace Infector {

Voice::Voice() { Reset(); }

void Voice::Init(float sr) {
  sampleRate = std::max(8000.0f, sr);
  ctrlInterval = std::max(1, (int)std::lround(32.0f * (sampleRate / 44100.0f)));
  Reset();
}

void Voice::Reset() {
  phase1 = phase2 = phaseSub = 0.0f;
  ctrlCounter = 0;
  smoothedCutoff = 60.0f;
  filter.ResetFilter();
  ampEnv.reset();
  filtEnv.reset();
}

void Voice::Trigger(int note, float vel, const InfectParams &params) {
  midiNote = note;
  velocity = std::clamp(vel, 0.05f, 1.0f);
  destPitch = (float)note;
  if (!ampEnv.isActive() || params.glide <= 0) {
    currentPitch = destPitch;
  }
  smoothedCutoff = (float)params.filterCutoff;
  ampEnv.trigger();
  filtEnv.trigger();
  ctrlCounter = ctrlInterval; // Update filter immediately on sample 0
}

void Voice::Release() {
  ampEnv.release();
  filtEnv.release();
}

float Voice::sampleTable(CBandlimitedTable *tbl, float phase, float scanRate, float pwOffset) {
  if (!tbl) return 0.0f;
  CAnyWaveLevel *lvl = tbl->GetTable(std::clamp(scanRate, 1e-6f, 0.45f));
  if (!lvl || !lvl->m_pData || lvl->m_nSize <= 0) return 0.0f;

  int sz = lvl->m_nSize;
  int mask = sz - 1;
  float fidx = phase * sz;
  int i0 = ((int)fidx) & mask;
  int i1 = (i0 + 1) & mask;
  float frac = fidx - std::floor(fidx);
  float s = lvl->m_pData[i0] + (lvl->m_pData[i1] - lvl->m_pData[i0]) * frac;

  if (pwOffset > 0.001f) {
    float fidx2 = (phase + pwOffset) * sz;
    int j0 = ((int)fidx2) & mask;
    int j1 = (j0 + 1) & mask;
    float frac2 = fidx2 - std::floor(fidx2);
    float s2 = lvl->m_pData[j0] + (lvl->m_pData[j1] - lvl->m_pData[j0]) * frac2;
    s = (s - s2) * 0.7f;
  }
  return s;
}

void Voice::Process(float *left, float *right, int numSamples,
                    const InfectParams &params, float lfo1Value, float lfo2Value,
                    float pwm1, float pwm2) {
  if (!ampEnv.isActive())
    return;

  int wA = std::clamp(params.waveformA, 0, 22);
  int wB = std::clamp(params.waveformB, 0, 22);
  int wC = std::clamp(params.subOscWave, 0, 20);

  CBandlimitedTable *tblA = tablesA[wA];
  CBandlimitedTable *tblB = tablesB[wB];
  CBandlimitedTable *tblC = tablesC[wC];

  float mixB = std::clamp(params.oscMix, 0, 240) / 240.0f;
  float mixA = 1.0f - mixB;
  float subVol = std::clamp(params.subOscVol, 0, 240) / 240.0f;

  float transposeSemi = (float)(std::clamp(params.transpose, 0, 72) - 48);
  float detuneSemi = (float)std::clamp(params.detune, 0, 240) / 240.0f; // up to +1 semitone detune

  // PWM offset (0..0.5) for pulse-capable waves (Infector wave 3 = PWM Sqr, etc.)
  float pwA = (wA == 3 || params.pwmRangeA > 0)
                  ? std::clamp((params.pwOffsetA / 240.0f) * 0.5f + pwm1 * (params.pwmRangeA / 240.0f) * 0.22f, 0.02f, 0.48f)
                  : 0.0f;
  float pwB = (wB == 3 || params.pwmRangeB > 0)
                  ? std::clamp((params.pwOffsetB / 240.0f) * 0.5f + pwm2 * (params.pwmRangeB / 240.0f) * 0.22f, 0.02f, 0.48f)
                  : 0.0f;

  // Glide rate
  float glideRate = (params.glide > 0)
                        ? 1.0f / (0.005f * std::pow(200.0f, params.glide / 240.0f) * sampleRate)
                        : 1.0f;

  // Key tracking contribution in Infector cutoff units (0..240)
  float ktrack = ((params.filterKeyTrack - 120.0f) / 120.0f) * (currentPitch - 48.0f) * 2.5f;
  float envDepth = ((params.filterModulation - 120.0f) / 120.0f) * 180.0f;
  float lfo1Cut = ((params.lfo1Amount1 - 120.0f) / 120.0f) * 80.0f * lfo1Value;
  float lfo1Env = 1.0f + ((params.lfo1Amount2 - 120.0f) / 120.0f) * 0.5f * lfo1Value;
  float lfo2Cut = ((params.lfo2Amount1 - 120.0f) / 120.0f) * 80.0f * lfo2Value;
  float lfo2Res = ((params.lfo2Amount2 - 120.0f) / 120.0f) * 80.0f * lfo2Value;

  float inertiaAlpha = 1.0f - (std::clamp(params.filterInertia, 0, 240) / 260.0f);

  for (int i = 0; i < numSamples; ++i) {
    // Glide pitch
    if (currentPitch != destPitch) {
      float diff = destPitch - currentPitch;
      if (std::abs(diff) <= glideRate * 12.0f)
        currentPitch = destPitch;
      else
        currentPitch += (diff > 0.0f ? 1.0f : -1.0f) * glideRate * 12.0f;
    }

    float aEnv = ampEnv.process(sampleRate, params.ampAttack, params.ampDecay,
                                params.ampSustain, params.ampRelease);
    float fEnv = filtEnv.process(sampleRate, params.filterAttack, params.filterDecay,
                                 params.filterSustain, params.filterRelease);

    // Filter shape curve
    float shapeExp = 0.35f + (std::clamp(params.filterShape, 0, 240) / 240.0f) * 2.0f;
    float shapedFEnv = (fEnv > 0.0f) ? std::pow(fEnv, shapeExp) : 0.0f;

    // Control-rate filter coefficient update
    if (++ctrlCounter >= ctrlInterval) {
      ctrlCounter = 0;
      float targetCut = (float)params.filterCutoff + ktrack +
                        shapedFEnv * envDepth * lfo1Env + lfo1Cut + lfo2Cut;
      targetCut = std::clamp(targetCut, 0.0f, 240.0f);
      smoothedCutoff += (targetCut - smoothedCutoff) * inertiaAlpha;
      float res = std::clamp((float)params.filterResonance + lfo2Res, 0.0f, 240.0f);
      filter.CalcCoeffs(std::clamp(params.filterType, 0, 17), smoothedCutoff, res,
                        sampleRate, 0.3f);
    }

    // Oscillator frequencies (standard MIDI A4=69 -> 440 Hz)
    float freq1 = 440.0f * std::pow(2.0f, (currentPitch - 69.0f) / 12.0f);
    float freq2 = 440.0f * std::pow(2.0f, (currentPitch + transposeSemi + detuneSemi - 69.0f) / 12.0f);
    float freqSub = freq1 * 0.5f;

    float inc1 = freq1 / sampleRate;
    float inc2 = freq2 / sampleRate;
    float incSub = freqSub / sampleRate;

    float s1 = sampleTable(tblA, phase1, inc1, pwA);
    float s2 = sampleTable(tblB, phase2, inc2, pwB);
    float sSub = sampleTable(tblC, phaseSub, incSub, 0.0f);

    phase1 += inc1; if (phase1 >= 1.0f) phase1 -= 1.0f;
    phase2 += inc2; if (phase2 >= 1.0f) phase2 -= 1.0f;
    phaseSub += incSub; if (phaseSub >= 1.0f) phaseSub -= 1.0f;

    // Tables output Buzz-scale (~±32000), normalize to ~±1.0 before filter
    float oscSum = (s1 * mixA + s2 * mixB + sSub * subVol * 0.5f) * (1.0f / 32768.0f);

    float filtered = (params.filterType == 17) ? oscSum : filter.ProcessSample(oscSum);
    if (!std::isfinite(filtered) || std::abs(filtered) > 100.0f) {
      filter.ResetFilter();
      filtered = 0.0f;
    }

    // Soft tanh saturation + amp envelope
    float out = std::tanh(filtered * 0.85f) * aEnv * velocity * 0.65f;
    left[i] += out;
    right[i] += out;
  }
}

} // namespace Infector
