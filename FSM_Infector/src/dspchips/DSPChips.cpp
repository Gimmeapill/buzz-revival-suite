#include "DSPChips.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace Infector {

// Definition of the extern from DSPChips.h
int intsinetable[2048];

// Safe dummy table for uninitialized states or fallback
// Large enough to handle cubic interpolation reads (size 4 -> mask 3 ->
// nWavePos 0..3 -> reads 0..6 with padding)
static float safeWaveData[32] = {0.0f};

// Aggregate init for CAnyWaveLevel (assuming POD-like behavior or public
// members)
static CAnyWaveLevel safeLevel = {safeWaveData, 4, 2, 44100.0f, 1.0f};

CBandlimitedTable::CBandlimitedTable()
    : m_pBuffer(nullptr), m_nBufSize(0), m_nLevels(0) {}

CBandlimitedTable::~CBandlimitedTable() {
  for (int i = 0; i < m_nLevels; ++i) {
    if (m_levels[i].m_pData) {
      delete[] m_levels[i].m_pData;
      m_levels[i].m_pData = nullptr;
    }
  }
}

void CBandlimitedTable::Make(float fMultiplyFactor, float fMaxScanRate,
                             float fCrispFactor) {
  if (!m_pBuffer || m_nBufSize <= 0)
    return;

  // Reset levels if re-making (though typically called once)
  for (int i = 0; i < m_nLevels; ++i) {
    delete[] m_levels[i].m_pData;
  }
  m_nLevels = 0;

  int size = m_nBufSize;
  float *src = m_pBuffer;

  // --- Level 0 ---
  // Allocate size + padding (4 floats) to safely handle non-masking cubic
  // interpolation routines
  m_levels[0].m_pData = new float[size + 4];

  // Copy source data
  std::memcpy(m_levels[0].m_pData, src, size * sizeof(float));

  // Fill padding with wrap-around data (first 4 samples)
  for (int k = 0; k < 4; ++k) {
    m_levels[0].m_pData[size + k] = m_levels[0].m_pData[k];
  }

  m_levels[0].m_nSize = size;
  m_levels[0].m_nBits = 0;
  int s = size;
  while (s > 1) {
    m_levels[0].m_nBits++;
    s >>= 1;
  }

  m_levels[0].m_fMaxScanRate = fMaxScanRate;
  m_levels[0].m_fMultiplier = fMultiplyFactor;

  m_nLevels++;

  // --- Subsequent Levels (Downsampling) ---
  int currentSize = size;
  float *currentData = m_levels[0].m_pData;

  while (currentSize > 64) { // Don't go too small
    int nextSize = currentSize / 2;
    float *newData = new float[nextSize + 4]; // Allocate with padding

    // Simple downsampling (box filter / averaging) to reduce aliasing
    for (int i = 0; i < nextSize; ++i) {
      int i2 = i * 2;
      // Use averaging of neighbors
      float v1 = currentData[(i2 - 1 + currentSize) % currentSize];
      float v2 = currentData[i2];
      float v3 = currentData[(i2 + 1) % currentSize];
      float v4 = currentData[(i2 + 2) % currentSize];

      // 0.25 * (v1 + 2*v2 + v3) approximation
      newData[i] = 0.25f * (v1 + 2.0f * v2 + v3);
    }

    // Apply padding
    for (int k = 0; k < 4; ++k) {
      newData[nextSize + k] = newData[k];
    }

    m_levels[m_nLevels].m_pData = newData;
    m_levels[m_nLevels].m_nSize = nextSize;
    m_levels[m_nLevels].m_nBits = m_levels[m_nLevels - 1].m_nBits - 1;
    m_levels[m_nLevels].m_fMaxScanRate =
        m_levels[m_nLevels - 1].m_fMaxScanRate * 2.0f;
    m_levels[m_nLevels].m_fMultiplier = fMultiplyFactor;

    currentSize = nextSize;
    currentData = newData;
    m_nLevels++;

    if (m_nLevels >= 128)
      break;
  }
}

CAnyWaveLevel *CBandlimitedTable::GetTable(float fScanRate) {
  if (m_nLevels <= 0) {
    // Fallback to prevent crash if table not initialized
    // This is critical if Make() failed, wasn't called (race condition),
    // or during early initialization.
    return &safeLevel;
  }

  // Find appropriate level based on scan rate (pitch)
  for (int i = 0; i < m_nLevels; i++) {
    if (fScanRate < m_levels[i].m_fMaxScanRate) {
      return &m_levels[i];
    }
  }
  // Return lowest resolution table if rate is very high
  return &m_levels[m_nLevels - 1];
}

} // namespace Infector
