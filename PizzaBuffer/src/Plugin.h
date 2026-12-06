#pragma once

#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

namespace PizzaBuffer {

struct Params {
  int bufferLength = 3; // 0..6 (1/8, 1/4, 1/2, 1, 2, 3, 4 ticks)
  int repeat = 4;       // 0..16 repetitions
  int reverse = 0;      // 0=No Rev., 1=All, 2=Even, 3=Odd
  int silent = 0;       // 0=No Silent, 1=Even, 2=Odd
  int fade = 0;         // 0..100 %
  int wetGain = 100;    // 0..100 %
  int dryThru = 1;      // 0=Pause during capture, 1=Continuous thru during capture
  int dryGain = 0;      // 0..100 %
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
  static constexpr int kMaxBufSamples = 262144; // >2.7s at 96 kHz

  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  double sampleRate = 44100.0;

  Params params;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  std::vector<float> bufL;
  std::vector<float> bufR;

  bool inRepeat = false;
  int pos = 0;
  int repIndex = 0;
  int capturedLen = 4096;

  int computeTargetBufSamples(double bpm) const;
  void resetCycle();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);
};

} // namespace PizzaBuffer
