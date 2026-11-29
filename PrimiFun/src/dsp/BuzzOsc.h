/*	CBuzzOsc
 *
 *		Bandlimited oscillators built in Buzz
 *		Ported to C++17 CLAP
 */

#pragma once
#include "DspUtils.h"
#include <cmath>
#include <vector>

namespace PrimiFun {

// Table structure
struct CBandlimitedTable {
  std::vector<float> data;
  int size = 2048;

  void GenerateSaw() {
    data.resize(size + 2); // +2 for padding

    // Additive synthesis for bandlimited saw
    // Sum first 256 harmonics to reduce aliasing
    for (int i = 0; i < size; ++i) {
      double t = (double)i / size;
      double val = 0.0;
      for (int k = 1; k < 256; ++k) {
        val += sin(2.0 * kPi * k * t) / k;
      }
      // Saw is -2/pi * sum
      val *= -2.0 / kPi;
      data[i] = (float)val * 32000.0f;
    }
    // Pad for interpolation
    data[size] = data[0];
    data[size + 1] = data[1];
  }
};

struct CBuzzOsc {
  const float *pSubTable;
  int iOscMask;
  double fPos;
  double fRate;
  int iLevel;

  float sampleRate;

  CBuzzOsc() : pSubTable(nullptr), fPos(0), sampleRate(44100.0f) {}

  // Init now requires the table to be passed in
  void Init(float sr, const float *tableData) {
    sampleRate = sr;
    pSubTable = tableData;
    iOscMask = 2047;
    iLevel = 0;
  }

  void SetFrequency(double freq) { fRate = 2048.0 * freq / sampleRate; }
};

struct CPwPulse : public CBuzzOsc {
  double fPWidth;
  int iDistance;
  double fDistance;

  CPwPulse() : CBuzzOsc() { fPWidth = 0.5; }

  void SetPWidth(double w) { fPWidth = w; }

  void Update() {
    double d = fPWidth * (2048 >> iLevel);
    iDistance = (int)d;
    fDistance = d - iDistance;
  }

  inline double GetSample() {
    if (!pSubTable)
      return 0.0;

    int ipos = (int)fPos;
    double frac = fPos - ipos;
    fPos += fRate;

    int idx0 = ipos & iOscMask;
    int idx1 = (ipos + 1) & iOscMask;
    int idx2 = (ipos + iDistance) & iOscMask;
    int idx3 = (ipos + iDistance + 1) & iOscMask;

    double s1 = pSubTable[idx0];
    double s2 = pSubTable[idx1];
    double s3 = pSubTable[idx2];
    double s4 = pSubTable[idx3];

    return (s1 - s3 + (s2 - s1) * frac - (s4 - s3) * (frac + fDistance));
  }
};

} // namespace PrimiFun
