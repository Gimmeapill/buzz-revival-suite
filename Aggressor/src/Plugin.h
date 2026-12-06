#pragma once

#include "Voice.h"
#include <clap/clap.h>
#include <string>
#include <vector>

constexpr int MAX_PRESETS = 64;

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
  kParamCount
};

struct AggressorPreset {
  std::string name;
  int oscType;
  int cutoff;
  int resonance;
  int envMod;
  int decay;
  int accentLevel;
  int fineTune;
  int volume;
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

  const std::vector<AggressorPreset> &getPresets() const { return presets; }
  void applyPreset(int presetIndex);

  static const clap_plugin_descriptor_t descriptor;

private:
  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  float sampleRate = 44100.0f;

  Aggressor::Voice voice;
  Aggressor::Parameters params;

  std::vector<int> heldNotes; // Mono-synth legato stack for true 303 slides!
  std::vector<AggressorPreset> presets;
  int currentPreset = 0;

  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);
  void updateVoiceParams();
  void loadPresetBank();
};
