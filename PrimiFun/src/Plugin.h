#pragma once

#include "Voice.h"
#include <clap/clap.h>
#include <string>
#include <vector>

constexpr int MAX_VOICES = 8;
constexpr int MAX_PRESETS = 64;
constexpr int kParamCount = 11;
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

struct PrimiPreset {
  std::string name;
  int attack;
  int decay;
  int sustain;
  int release;
  int pwidth;
  int fenv;
  int fres;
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
  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);
  void handleMidi(const clap_event_midi_t *event);

  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

  const std::vector<PrimiPreset> &getPresets() const { return presets; }
  void applyPreset(int presetIndex); // 1-based; 0 = Manual

  static const clap_plugin_descriptor_t descriptor;

private:
  const clap_host_t *host;
  const clap_host_params_t *hostParams;
  float sampleRate;

  PrimiFun::Voice voices[MAX_VOICES];
  CSaturator busSaturator;
  std::vector<double> mixBus;

  std::vector<PrimiPreset> presets;
  int currentPreset; // 0 = Manual, 1..N = active preset

  int findVoice(int note);
  int allocVoice();
  void loadPresetBank();

  PrimiFun::PrimiParams params;
};
