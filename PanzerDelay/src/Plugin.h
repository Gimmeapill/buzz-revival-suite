#pragma once

#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

namespace PanzerDelay {

struct Params {
  int dryAmp = 240;        // 0..240 (0=-inf, 240=0dB)
  int dryLeftPan = 0;      // 0..240 (0=100% L, 120=Mid, 240=100% R)
  int dryRightPan = 240;   // 0..240
  int delayUnit = 0;       // 0=Ticks, 1=Ticks/256, 2=Samples, 3=ms
  int filterType = 1;      // 0=None, 1=LP, 2=HP, 3=BP
  int cutoff = 120;        // 0..240 (440..8000 Hz)
  int resonance = 120;     // 0..240 (Q 0.01..1.00 -> musical 0.5..6.0? keep exact RBJ Q)
  int leftDelayLen = 3;    // 1..20000
  int rightDelayLen = 3;   // 1..20000
  int wetAmp = 240;        // 0..240
  int wetLeftPan = 240;    // 0..240
  int wetRightPan = 0;     // 0..240
  int feedbackAmp = 150;   // 0..239
  int pingPong = 0;        // 0=Off, 1=On
  int fbSpread = 120;      // 0..240 (0=100% inside, 120=No change, 240=100% outside)
};

struct Biquad {
  float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
  float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

  void reset() { x1 = x2 = y1 = y2 = 0.0f; }

  void setRBJ(int type, double fc, double Q, double sr);

  inline float process(float x) {
    float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    if (std::abs(y) < 1e-18f) y = 0.0f;
    x2 = x1; x1 = x;
    y2 = y1; y1 = y;
    return y;
  }
};

class Plugin {
public:
  Plugin(const clap_host_t *host);
  ~Plugin();

  bool init();
  void activate(double sampleRate, uint32_t minFrames, uint32_t maxFrames);
  void deactivate();
  clap_process_status process(const clap_process_t *process);
  const void *getExtension(const char *id);

  bool getParamValue(clap_id param_id, double *value);
  void handleParamValue(const clap_event_param_value_t *event);
  void handleMidi(const clap_event_midi_t *event);
  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

  const BuzzRevival::PresetBank &presetBank() const { return bank; }
  void applyPreset(int oneBasedIdx);

  static const clap_plugin_descriptor_t descriptor;

private:
  static constexpr int kMaxDelayFrames = 524288; // Power of 2 (~5.46s at 96 kHz)
  static constexpr int kDelayMask = kMaxDelayFrames - 1;

  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  double sampleRate = 44100.0;

  Params params;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  std::vector<float> bufL;
  std::vector<float> bufR;
  int writePos = 0;

  Biquad filterL;
  Biquad filterR;
  float limEnv = 1.0f;
  bool filterDirty = true;

  int delayLenToSamples(int unit, int len, double bpm) const;
  void updateFilters();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);
};

} // namespace PanzerDelay
