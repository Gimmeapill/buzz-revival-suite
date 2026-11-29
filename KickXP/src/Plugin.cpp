#include "Plugin.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

// Parameter IDs
enum ParamIds {
  kParamVolume = 0,
  kParamStartFreq,
  kParamEndFreq,
  kParamToneDecay,
  kParamToneShape,
  kParamDecSlope,
  kParamDecTime,
  kParamRelSlope,
  kParamBDecay,
  kParamCDecay,
  kParamClick,
  kParamBuzz,
  kParamPunch,
  kParamCount
};

Plugin::Plugin(const clap_host_t *h) : host(h) {}

Plugin::~Plugin() {}

bool Plugin::init() { return true; }

void Plugin::activate(double sr, uint32_t minFrames, uint32_t maxFrames) {
  sampleRate = sr;
  voice.setSampleRate((float)sr);
  params.update((float)sr);
}

void Plugin::deactivate() {}

clap_process_status Plugin::process(const clap_process_t *process) {
  const uint32_t frames = process->frames_count;
  const uint32_t nevents = process->in_events->size(process->in_events);
  uint32_t ev_index = 0;
  uint32_t current_frame = 0;

  float *outL = process->audio_outputs[0].data32[0];
  float *outR = process->audio_outputs[0].data32[1];

  // Clear output buffer first (Voice::process adds to it)
  std::memset(outL, 0, frames * sizeof(float));
  std::memset(outR, 0, frames * sizeof(float));

  while (current_frame < frames) {
    uint32_t block_end = frames;

    // Check for next event
    if (ev_index < nevents) {
      const clap_event_header_t *hdr =
          process->in_events->get(process->in_events, ev_index);
      // Ensure we don't process past the event time
      if (hdr->time < frames && hdr->time > current_frame) {
        block_end = hdr->time;
      } else if (hdr->time <= current_frame) {
        block_end = current_frame; // Process immediately
      }
    }

    // Render audio current_frame -> block_end
    uint32_t process_count = block_end - current_frame;
    if (process_count > 0) {
      voice.process(outL + current_frame, outR + current_frame, process_count);
      current_frame += process_count;
    }

    // Process events at this timestamp
    while (ev_index < nevents) {
      const clap_event_header_t *hdr =
          process->in_events->get(process->in_events, ev_index);
      if (hdr->time > current_frame)
        break; // Future event

      if (hdr->type == CLAP_EVENT_NOTE_ON) {
        handleNoteOn((const clap_event_note_t *)hdr);
      } else if (hdr->type == CLAP_EVENT_NOTE_OFF) {
        handleNoteOff((const clap_event_note_t *)hdr);
      } else if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
        handleParamValue((const clap_event_param_value_t *)hdr);
      }
      ev_index++;
    }
  }

  return CLAP_PROCESS_CONTINUE;
}

// Old handleInputEvents removed as it is now integrated into process
void Plugin::handleInputEvents(const clap_input_events_t *events) {}

void Plugin::handleNoteOn(const clap_event_note_t *event) {
  if (event->velocity > 0.0) {
    voice.trigger(event->key, (float)event->velocity, params);
  }
}

void Plugin::handleNoteOff(const clap_event_note_t *event) { voice.release(); }

// Simplified Handle Param Value
// Simplified Handle Param Value
void Plugin::handleParamValue(const clap_event_param_value_t *event) {
  float val = (float)event->value;
  switch (event->param_id) {
  case kParamStartFreq:
    params.startFreq = val;
    break;
  case kParamDecTime:
    params.decTime = val;
    break;
  case kParamPunch:
    params.punchAmt = val;
    break;
  case kParamClick:
    params.clickAmt = val;
    break;
  }
  params.update((float)sampleRate);
}

// Simplified Get Param Value
bool Plugin::getParamValue(clap_id param_id, double *value) {
  switch (param_id) {
  case kParamStartFreq:
    *value = params.startFreq;
    return true;
  case kParamDecTime:
    *value = params.decTime;
    return true;
  case kParamPunch:
    *value = params.punchAmt;
    return true;
  case kParamClick:
    *value = params.clickAmt;
    return true;
  }
  return false;
}

// ----------------------------------------------------------------------
// Boilerplate / Entry Point
// ----------------------------------------------------------------------

const clap_plugin_descriptor_t Plugin::descriptor = {
    .clap_version = CLAP_VERSION_INIT,
    .id = "org.buzzmachines.kickxp",
    .name = "KickXP",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "1.0.0",
    .description = "Kick Drum Synthesizer (FSM KickXP Port)",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_INSTRUMENT,
                                 CLAP_PLUGIN_FEATURE_DRUM, "kick", nullptr}};

static const void *get_extension(const struct clap_plugin *plugin,
                                 const char *id) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  if (p)
    return p->getExtension(id);
  return nullptr;
}

// Parameter definition helper
static uint32_t params_count(const struct clap_plugin *plugin) { return 4; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index,
                        clap_param_info_t *info) {
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  // Bitwig and other hosts often require 'cookie' to be set.
  // We can just use the index or the ID cast to void*.
  info->cookie = (void *)(uintptr_t)index;
  strncpy(info->module, "Main", CLAP_NAME_SIZE);

  switch (index) {
  case 0:
    info->id = kParamStartFreq;
    strncpy(info->name, "Start Freq", CLAP_NAME_SIZE);
    info->min_value = 0;
    info->max_value = 255;
    info->default_value = 100; // Generic default
    break;
  case 1:
    info->id = kParamDecTime;
    strncpy(info->name, "Decay", CLAP_NAME_SIZE);
    info->min_value = 0;
    info->max_value = 255;
    info->default_value = 150;
    break;
  case 2:
    info->id = kParamPunch;
    strncpy(info->name, "Punch", CLAP_NAME_SIZE);
    info->min_value = 0;
    info->max_value = 100;
    info->default_value = 5;
    break;
  case 3:
    info->id = kParamClick;
    strncpy(info->name, "Click", CLAP_NAME_SIZE);
    info->min_value = 0;
    info->max_value = 255;
    info->default_value = 0; // Added Click
    break;
  default:
    return false;
  }
  return true;
}
static bool params_value(const struct clap_plugin *plugin, clap_id param_id,
                         double *value) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  if (!p)
    return false;

  return p->getParamValue(param_id, value);
}

static bool params_value_to_text(const struct clap_plugin *plugin,
                                 clap_id param_id, double value, char *display,
                                 uint32_t size) {
  std::snprintf(display, size, "%.2f", value);
  return true;
}

static bool params_text_to_value(const struct clap_plugin *plugin,
                                 clap_id param_id, const char *display,
                                 double *value) {
  *value = std::strtod(display, nullptr);
  return true;
}

static void params_flush(const struct clap_plugin *plugin,
                         const clap_input_events_t *in,
                         const clap_output_events_t *out) {}

const clap_plugin_params_t params_extension = {
    .count = params_count,
    .get_info = params_info,
    .get_value = params_value,
    .value_to_text = params_value_to_text,
    .text_to_value = params_text_to_value,
    .flush = params_flush};

// Note Ports
static uint32_t note_ports_count(const clap_plugin_t *plugin, bool is_input) {
  return is_input ? 1 : 0;
}
static bool note_ports_get(const clap_plugin_t *plugin, uint32_t index,
                           bool is_input, clap_note_port_info_t *info) {
  if (!is_input || index > 0)
    return false;
  info->id = 0;
  strncpy(info->name, "Note Input", CLAP_NAME_SIZE);
  info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
  info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
  return true;
}

const clap_plugin_note_ports_t note_ports_extension = {
    .count = note_ports_count, .get = note_ports_get};

// Audio Ports
static uint32_t audio_ports_count(const clap_plugin_t *plugin, bool is_input) {
  return is_input ? 0 : 1;
}
static bool audio_ports_get(const clap_plugin_t *plugin, uint32_t index,
                            bool is_input, clap_audio_port_info_t *info) {
  if (is_input || index > 0)
    return false;
  info->id = 0;
  strncpy(info->name, "Stereo Out", CLAP_NAME_SIZE);
  info->flags = CLAP_AUDIO_PORT_IS_MAIN;
  info->channel_count = 2;
  info->port_type = CLAP_PORT_STEREO;
  return true;
}

const clap_plugin_audio_ports_t audio_ports_extension = {
    .count = audio_ports_count, .get = audio_ports_get};

// State Extension
bool Plugin::stateSave(const clap_ostream_t *stream) {
  int64_t written = stream->write(stream, &params, sizeof(KickXP::Parameters));
  return written == sizeof(KickXP::Parameters);
}

bool Plugin::stateLoad(const clap_istream_t *stream) {
  int64_t read = stream->read(stream, &params, sizeof(KickXP::Parameters));
  if (read == sizeof(KickXP::Parameters)) {
    params.update((float)sampleRate);
    return true;
  }
  return false;
}

// Extension Glue
static bool state_save(const clap_plugin_t *plugin,
                       const clap_ostream_t *stream) {
  return ((Plugin *)plugin->plugin_data)->stateSave(stream);
}
static bool state_load(const clap_plugin_t *plugin,
                       const clap_istream_t *stream) {
  return ((Plugin *)plugin->plugin_data)->stateLoad(stream);
}
static const clap_plugin_state_t state_extension = {.save = state_save,
                                                    .load = state_load};

const void *Plugin::getExtension(const char *id) {
  if (strcmp(id, CLAP_EXT_PARAMS) == 0)
    return &params_extension;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0)
    return &note_ports_extension;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0)
    return &audio_ports_extension;
  if (strcmp(id, CLAP_EXT_STATE) == 0)
    return &state_extension;
  return nullptr;
}

// Factory
static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *factory,
                                          const clap_host_t *host,
                                          const char *plugin_id) {
  if (strcmp(plugin_id, Plugin::descriptor.id) != 0)
    return nullptr;

  Plugin *p = new Plugin(host);

  // Create C-callable wrapper structure?
  // CLAP is C API. We need to allocate clap_plugin_t and stash our C++ object
  // in plugin_data.
  clap_plugin_t *clap_plugin = new clap_plugin_t;
  clap_plugin->desc = &Plugin::descriptor;
  clap_plugin->plugin_data = p;
  clap_plugin->init = [](const clap_plugin_t *p) -> bool {
    return ((Plugin *)p->plugin_data)->init();
  };
  clap_plugin->destroy = [](const clap_plugin_t *p) {
    delete (Plugin *)p->plugin_data;
    delete p;
  };
  clap_plugin->activate = [](const clap_plugin_t *p, double sr, uint32_t min,
                             uint32_t max) -> bool {
    ((Plugin *)p->plugin_data)->activate(sr, min, max);
    return true;
  };
  clap_plugin->deactivate = [](const clap_plugin_t *p) {
    ((Plugin *)p->plugin_data)->deactivate();
  };
  clap_plugin->start_processing = [](const clap_plugin_t *p) -> bool {
    return true;
  };
  clap_plugin->stop_processing = [](const clap_plugin_t *p) {};
  clap_plugin->reset = [](const clap_plugin_t *p) {};
  clap_plugin->process =
      [](const clap_plugin_t *p,
         const clap_process_t *process) -> clap_process_status {
    return ((Plugin *)p->plugin_data)->process(process);
  };
  clap_plugin->get_extension = get_extension;
  clap_plugin->on_main_thread = [](const clap_plugin_t *p) {};

  return clap_plugin;
}

static uint32_t get_plugin_count(const clap_plugin_factory_t *factory) {
  return 1;
}
static const clap_plugin_descriptor_t *
get_plugin_descriptor(const clap_plugin_factory_t *factory, uint32_t index) {
  if (index == 0)
    return &Plugin::descriptor;
  return nullptr;
}

const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = get_plugin_count,
    .get_plugin_descriptor = get_plugin_descriptor,
    .create_plugin = create_plugin};

// Entry point
extern "C" const void *get_factory(const char *factory_id) {
  if (strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0)
    return &plugin_factory;
  return nullptr;
}

extern "C" bool clap_init(const char *p) { return true; }
extern "C" void clap_deinit() {}

// CLAP Entry Point Symbol
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {.clap_version = CLAP_VERSION_INIT,
                                        .init = clap_init,
                                        .deinit = clap_deinit,
                                        .get_factory = get_factory};
