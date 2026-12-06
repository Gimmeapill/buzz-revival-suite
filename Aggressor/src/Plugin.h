#pragma once

#include "Voice.h"
#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

enum ParamIds {
  kParamOscType = 0,
  kParamCutoff,
  kParamResonance,
  kParamEnvMod,
  kParamDecay,
  kParamAccentLevel,
  kParamFineTune,
  kParamVolume,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamCount
};

class Plugin {
public:
  Plugin(const clap_host_t *h);
  ~Plugin();

  bool init();
  void activate(double sr, uint32_t minFrames, uint32_t maxFrames);
  void deactivate();
  clap_process_status process(const clap_process_t *process);

  const void *getExtension(const char *id);

  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

  bool getParamValue(clap_id param_id, double *value);
  void handleParamValue(const clap_event_param_value_t *event);
  void handleMidi(const clap_event_midi_t *event);

  const BuzzRevival::PresetBank &presetBank() const { return bank; }
  void applyPreset(int presetIndex);

  static const clap_plugin_descriptor_t descriptor;

private:
  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  float sampleRate = 44100.0f;

  Aggressor::Voice voice;
  Aggressor::Parameters params;

  std::vector<int> heldNotes;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);
  void updateVoiceParams();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);
};
