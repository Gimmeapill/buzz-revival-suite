#pragma once

#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <cstdint>
#include <string>
#include <vector>

namespace rIDMa {

struct Params {
  int length = 50;      // 1..100 (Free: 10..1000 ms; Sync: 1/16..100/16 ticks)
  int count = 1;        // 1..16 parts
  int reverse = 100;    // 0..100 % probability of reversing a part
  int crossfade = 10;   // 0..100 % crossfade between parts
  int repeat = 0;       // 0..100 % probability of repeating previous part
  int silence = 0;      // 0..100 % probability of muting a part
  int tempoSync = 0;    // 0=Free (10ms steps), 1=Tempo Sync (ticks/16)
  int mix = 100;        // 0..100 % Wet/Dry mix (100% = send FX)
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
  static constexpr int kMaxCycleSamples = 1048576; // >10.9s at 96 kHz

  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  double sampleRate = 44100.0;

  Params params;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  // Double-buffered stereo cycle memory
  std::vector<float> bufL[2];
  std::vector<float> bufR[2];
  int writeBank = 0;

  int writePos = 0;
  int writePartLen = 22050;
  int writeCount = 1;

  int playPartLen = 22050;
  int playCount = 1;
  int playPartPos = 0;
  int curPart = 0;
  bool curReverse = true;
  bool curSilent = false;
  bool hasPlayedOnce = false;

  // Previous part state for smooth boundary crossfade
  float lastOutL = 0.0f;
  float lastOutR = 0.0f;
  float fadeFromL = 0.0f;
  float fadeFromR = 0.0f;

  uint32_t rngState = 0x2468ACE1u;

  int nextRand100();
  int nextRandInt(int n);
  int computePartSamples(double bpm) const;
  void pickNextPart();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);
};

} // namespace rIDMa
