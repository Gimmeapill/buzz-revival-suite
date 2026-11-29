/*	FilterQ
 *
 *		One pole resonant filter
 *      Ported to C++17 CLAP
 */

#pragma once
#include "DspUtils.h"

struct FilterQ {

  double fCutOff;
  double fResonance;
  double fLowpass;
  double fBandpass;
  double fHighpass;

  void Clear() {
    fLowpass = 0;
    fBandpass = 0;
    fHighpass = 0;
  }

  // Single sample work
  /*
  void Process(float &sample) {
     // ...
  }
  */
  // But original code uses blocks with optimized loops.
  // We can keep it inline or method. The original `Work` processes a block.
  // For per-sample processing (typical in modern loops), we might adapt.
  // But `CTrack::Work` calls it per sample indirectly inside loop or block?
  // Actually `CTrack::Work` calls `Saturator` on block, but for Filter it does
  // it per sample inline? Wait, original `CTrack::Work` lines 420-422: L += t *
  // B; ... It implements the filter INLINE in `CTrack::Work`! But `FilterQ`
  // struct exists in `Filter.h`. Ah, `CTrack::Work` uses `cFilter` members but
  // implements logic manually there? Lines 420-422 match FilterQ logic. Let's
  // implement the logic here so we can call it.

  void Step(double &input) {
    double L = fLowpass;
    double B = fBandpass;
    double H = fHighpass;
    double f = fCutOff;
    double q = fResonance;

    // Note: CTrack::Work uses "t" as (vol * fe) mixed with B?
    // Wait, CTrack::Work:
    // L += t * B;  <-- "t" is vol*fe (envelope mod?) effectively Frequency
    // modulation? Actually line 420: L += t * B ?? In FilterQ::Work: L += f *
    // B; So in CTrack, "t" is the cutoff frequency! t = vol * fe; where fe =
    // fEnvMod. So cutoff is modulated by envelope volume.

    // This class is just state holder in CTrack?
    // No, CTrack has `FilterQ cFilter`.
    // But `CTrack::Work` implements the loop manually using `cFilter` members
    // but seemingly REPLACES `f` with `t`. So we might need to expose members
    // or provide a flexible step function. Let's provide a Step function that
    // takes cutoff frequency as arg.
  }

  // Standard FilterQ implementation matching `Filter.h` Work
  void WorkBlock(float *pout, int numsamples) {
    double L = fLowpass;
    double B = fBandpass;
    double H = fHighpass;
    double f = fCutOff;
    double q = fResonance;

    for (int i = 0; i < numsamples; ++i) {
      L += f * B;
      H = pout[i] - L - q * B;
      B += f * H;
      pout[i] = (float)L;
    }
    fLowpass = L;
    fBandpass = B;
    fHighpass = H;
  }
};
