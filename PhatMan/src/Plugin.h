#pragma once

#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

namespace PhatMan {

struct Params {
  int dryOut = 240;        // 0..240 (0=-inf, 240=0dB)
  int minDelay = 20;       // 1..100 (0.1..10.0 ms)
  int modDepth = 10;       // 1..100 (0.1..10.0 ms)
  int lfoRate = 10;        // 0..254 (0..239 Hz, 240..254 tempo-synced)
  int wetOut = 240;        // 0..240 (0=-inf, 240=0dB)
  int feedback = 96;       // 0..128 (64=0%, 0=-100%, 128=+100%)
  int stereoPhasing = 32;  // 0..128 (64=0 deg, 0=-180 deg, 128=+180 deg)
  int lfoShape = 4;        // 0=Sine, 1=Tri, 2=SawUp, 3=SawDn, 4=Phat, 5..7=Weirdo1..3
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
  static constexpr int kTableBits = 13;
  static constexpr int kTableSize = 1 << kTableBits; // 8192
  static constexpr int kMaxDelay = 32768;            // Power of 2 (supports up to 192 kHz)
  static constexpr int kDelayMask = kMaxDelay - 1;

  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  double sampleRate = 44100.0;

  Params params;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  std::vector<float> buffer;
  int writePos = 0;
  double lfoPhase = 0.0;
  float lastPosL = 0.0f;
  float lastPosR = 0.0f;
  float acPosL = 0.0f;
  float acPosR = 0.0f;
  bool posDirty = false;
  bool hasLastPos = false;
  float fbLimiter = 0.995f;

  static bool tablesInited;
  static std::vector<float> funcTable; // 7 shapes * 8192
  static void initTables();

  float evalLfo(int shape, double phaseRad) const;
  double lfoRateToDeltaPhase(int rate, double bpm) const;
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);
};

} // namespace PhatMan
