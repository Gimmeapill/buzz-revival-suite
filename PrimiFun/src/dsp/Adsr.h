/*	CAdsrEnv
 *
 *		ADSR with linear attack, exp decay and release, click removal
 *      Ported to C++17 CLAP (fixed zero-attack & state transitions)
 */

#pragma once
#include "DspUtils.h"
#include <algorithm>

#ifndef dspcAdsr_StartVol
#define dspcAdsr_StartVol 0.001
#endif

class CAdsrEnv {
  enum { sAttack = 0, sDecay, sSustain, sRelease, sStopped };

  double fMsToSample;
  double fLogStep;
  double fLinStep;
  int iState;
  int iAttack;
  int iDecay;
  int iRelease;
  double fInvAttack;
  double fInvDecay;
  double fInvRelease;
  double fSustain;
  double fAmplitude;
  float sampleRate;

public:
  double fVolume;
  int iCount;

  CAdsrEnv() : sampleRate(44100.0f) { Init(44100.0f); }

  void Init(float sr) {
    sampleRate = sr;
    fMsToSample = (double)sampleRate / 1000.0;
    SetAdsr(10, 500, 0.5, 2000);
    Reset();
  }

  void Reset() {
    iState = sStopped;
    fLinStep = 0.0;
    fLogStep = 1.0;
    iCount = 0x7FFFFFFF;
    fVolume = 0.0;
  }

  bool IsPlaying() const { return (iState < sStopped); }

  void Stop() { Reset(); }

  void SetAttack(double a) {
    iAttack = std::max(1, (int)floor(a * fMsToSample));
    fInvAttack = 1.0 / (double)iAttack;
  }

  void SetDecay(double a) {
    iDecay = std::max(1, (int)floor(a * fMsToSample));
    fInvDecay = 1.0 / (double)iDecay;
  }

  void SetRelease(double a) {
    iRelease = std::max(1, (int)floor(a * fMsToSample));
    fInvRelease = 1.0 / (double)iRelease;
  }

  void SetSustain(double s) { fSustain = std::clamp(s, 0.0, 1.0); }

  void SetAdsr(double a, double d, double s, double r) {
    SetAttack(a);
    SetDecay(d);
    SetRelease(r);
    SetSustain(s);
  }

  double GetAvailability() const {
    if (iState == sStopped)
      return 0.0;
    if (iState > sAttack)
      return fVolume;
    return fAmplitude;
  }

  void NoteOn(double a = 1.0) {
    fAmplitude = std::max(0.0001, a);
    fVolume = fAmplitude * dspcAdsr_StartVol;
    iCount = iAttack;
    fLinStep =
        DspCalcLinStep(fAmplitude * dspcAdsr_StartVol, fAmplitude, fInvAttack);
    fLogStep = 1.0;
    iState = sAttack;
  }

  void NoteOff() {
    if (iState < sRelease) {
      double cur = std::max(fVolume, 0.0001);
      fLogStep = DspCalcLogStep(cur, dspcAdsr_StartVol, fInvRelease);
      fLinStep = DspCalcLinStep(fAmplitude * dspcAdsr_StartVol, 0.0, fInvRelease);
      iCount = iRelease;
      iState = sRelease;
    }
  }

  double Work() {
    if (iState >= sStopped)
      return 0.0;
    double lns;
    double lgs = GetStep(lns);
    double vol = fVolume;
    iCount--;
    fVolume = fVolume * lgs + lns;
    if (fVolume < 0.0)
      fVolume = 0.0;
    return vol;
  }

  double GetStep(double &l) {
    if (iCount <= 0) {
      switch (++iState) {
      case sDecay:
        fVolume = fAmplitude; // Ensure peak is reached cleanly even on fast attack
        if (fSustain <= 0.001) {
          fLogStep = DspCalcLogStep(1.0, dspcAdsr_StartVol, fInvDecay);
          fLinStep =
              DspCalcLinStep(fAmplitude * dspcAdsr_StartVol, 0.0, fInvDecay);
          iState = sRelease;
        } else {
          fLogStep = DspCalcLogStep(1.0, fSustain, fInvDecay);
          fLinStep = 0.0;
        }
        iCount = iDecay;
        break;
      case sSustain:
        fVolume = fAmplitude * fSustain;
        fLinStep = 0.0;
        fLogStep = 1.0;
        iCount = 0x7FFFFFFF;
        break;
      case sStopped:
      default:
        iState = sStopped;
        fLinStep = 0.0;
        fLogStep = 1.0;
        iCount = 0x7FFFFFFF;
        fVolume = 0.0;
        break;
      }
    }
    l = fLinStep;
    return fLogStep;
  }
};
