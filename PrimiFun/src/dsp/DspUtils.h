#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

// Constants
constexpr double kPi = 3.14159265358979323846;

// Fast conversions and math helpers
inline int DspFastD2I(double n) {
  // Standard cast for modern CPUs. The magic number trick is less needed now.
  return (int)n;
}

inline double DspFastRand() {
  static std::mt19937 gen(
      0x16BA2118); // Fixed seed for reproducibility or use rd()
  static std::uniform_real_distribution<double> dist(0.0, 1.0);
  return dist(gen);
}

inline double DspFastRand(double a) { return a * DspFastRand(); }

inline double DspDbToAmplitude(double db) {
  return pow(10.0, db * (1.0 / 20.0));
}
inline double DspAmplitudeToDb(double a) { return 20.0 * log10(a); }

inline double DspCalcLogStep(double from, double to, double invtime) {
  return pow(to / from, invtime);
}
inline double DspCalcLinStep(double from, double to, double invtime) {
  return (to - from) * invtime;
}

// FPU Config - No-op on modern architectures
inline void DspFPUConfigRoundDown() {}
inline void DspFPUConfigReset() {}

template <class T> inline void DspSwap(T &a, T &b) { std::swap(a, b); }
template <class T> inline void DspClamp(T &x, T a, T b) {
  x = std::clamp(x, a, b);
}
template <class T> inline T DspMinMax(T x, T a, T b) {
  return std::clamp(x, a, b);
}
