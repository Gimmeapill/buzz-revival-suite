#pragma once

#include "Voice.h"
#include <clap/clap.h>
#include <clap/ext/state.h>

class Plugin {
public:
  Plugin(const clap_host_t *host);
  virtual ~Plugin();

  // CLAP Interfaces
  bool init();
  void activate(double sampleRate, uint32_t minFrames, uint32_t maxFrames);
  void deactivate();
  clap_process_status process(const clap_process_t *process);

  // Extensions
  static const clap_plugin_descriptor_t descriptor;
  const void *getExtension(const char *id);

  // Internal API
  bool getParamValue(clap_id param_id, double *value);

  // State Extension
  bool stateSave(const clap_ostream_t *stream);
  bool stateLoad(const clap_istream_t *stream);

protected:
  // Internal helpers
  void handleInputEvents(const clap_input_events_t *events);
  void handleParamValue(const clap_event_param_value_t *event);
  void handleNoteOn(const clap_event_note_t *event);
  void handleNoteOff(const clap_event_note_t *event);

  const clap_host_t *host;
  KickXP::Voice voice;
  KickXP::Parameters params;

  double sampleRate = 44100.0;
};
