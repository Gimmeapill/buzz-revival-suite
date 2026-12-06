#pragma once

#include "Voice.h"
#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

constexpr int MAX_VOICES = 8;
constexpr int kParamCount = 14;
constexpr int kParamVolume = 0;
constexpr int kParamAttack = 1;
constexpr int kParamDecay = 2;
constexpr int kParamSustain = 3;
constexpr int kParamRelease = 4;
constexpr int kParamPWidth = 5;
constexpr int kParamFEnv = 6;
constexpr int kParamFRes = 7;
constexpr int kParamBuzzMode = 8;
constexpr int kParamMaxVoices = 9;
constexpr int kParamPreset = 10;
constexpr int kParamSaveOverwrite = 11;
constexpr int kParamSaveNew = 12;
constexpr int kParamReloadBank = 13;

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
  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);
  void handleMidi(const clap_event_midi_t *event);

  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

  const BuzzRevival::PresetBank &presetBank() const { return bank; }
  void applyPreset(int presetIndex);

  static const clap_plugin_descriptor_t descriptor;

private:
  const clap_host_t *host;
  const clap_host_params_t *hostParams;
  float sampleRate;

  PrimiFun::Voice voices[MAX_VOICES];
  CSaturator busSaturator;
  std::vector<double> mixBus;

  BuzzRevival::PresetBank bank;
  int currentPreset;

  int findVoice(int note);
  int allocVoice();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);

  PrimiFun::PrimiParams params;
};
