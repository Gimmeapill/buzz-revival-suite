#pragma once

#include "Voice.h"
#include "../../common/PresetBank.h"
#include <clap/clap.h>
#include <string>
#include <vector>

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
  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);
  void handleMidi(const clap_event_midi_t *event);
  void handleParamValue(const clap_event_param_value_t *event);

  const BuzzRevival::PresetBank &presetBank() const { return bank; }
  void applyPreset(int oneBasedIdx);

  static const clap_plugin_descriptor_t descriptor;

private:
  const clap_host_t *host;
  const clap_host_params_t *hostParams = nullptr;
  double sampleRate = 44100.0;

  Infector::InfectParams params;
  BuzzRevival::PresetBank bank;
  int currentPreset = 0;

  static const int MAX_VOICES = 8;
  Infector::Voice voices[MAX_VOICES];
  int activeNotes[MAX_VOICES];

  int findVoice(int note);
  int allocVoice();
  std::vector<std::pair<std::string, int>> captureCurrentValues() const;
  void rescanHost(uint32_t flags);

  float lfo1Phase = 0.0f;
  float lfo2Phase = 0.0f;
  float pwm1Phase = 0.0f;
  float pwm2Phase = 0.0f;
};
