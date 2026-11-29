#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace PrimiFun;

static std::string extractJsonString(const std::string &obj, const std::string &key) {
  std::string needle = "\"" + key + "\"";
  size_t pos = obj.find(needle);
  if (pos == std::string::npos) return "";
  pos = obj.find(':', pos + needle.size());
  if (pos == std::string::npos) return "";
  pos = obj.find('"', pos + 1);
  if (pos == std::string::npos) return "";
  size_t end = obj.find('"', pos + 1);
  if (end == std::string::npos) return "";
  return obj.substr(pos + 1, end - pos - 1);
}

static int extractJsonInt(const std::string &obj, const std::string &key, int fallback) {
  std::string needle = "\"" + key + "\"";
  size_t pos = obj.find(needle);
  if (pos == std::string::npos) return fallback;
  pos = obj.find(':', pos + needle.size());
  if (pos == std::string::npos) return fallback;
  const char *s = obj.c_str() + pos + 1;
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
  char *endptr = nullptr;
  long v = std::strtol(s, &endptr, 10);
  if (endptr == s) return fallback;
  return (int)v;
}

void Plugin::loadPresetBank() {
  presets.clear();

  // 1. Try loading user-editable JSON bank: ~/.config/PrimiFun/presets.json
  const char *home = std::getenv("HOME");
  if (home && *home) {
    std::string path = std::string(home) + "/.config/PrimiFun/presets.json";
    std::ifstream in(path);
    if (in.is_open()) {
      std::ostringstream ss;
      ss << in.rdbuf();
      std::string content = ss.str();
      size_t pos = 0;
      while (presets.size() < MAX_PRESETS) {
        size_t ob = content.find('{', pos);
        if (ob == std::string::npos) break;
        size_t cb = content.find('}', ob);
        if (cb == std::string::npos) break;
        std::string obj = content.substr(ob, cb - ob + 1);
        pos = cb + 1;
        // Only treat objects that contain "attack" or "res" as presets
        if (obj.find("\"attack\"") == std::string::npos &&
            obj.find("\"res\"") == std::string::npos) {
          continue;
        }
        PrimiPreset pr;
        pr.name = extractJsonString(obj, "name");
        if (pr.name.empty()) pr.name = "Preset " + std::to_string(presets.size() + 1);
        pr.attack = std::clamp(extractJsonInt(obj, "attack", 0), 0, 120);
        pr.decay = std::clamp(extractJsonInt(obj, "decay", 42), 0, 120);
        pr.sustain = std::clamp(extractJsonInt(obj, "sustain", 0), 0, 128);
        pr.release = std::clamp(extractJsonInt(obj, "release", 62), 0, 120);
        pr.pwidth = std::clamp(extractJsonInt(obj, "pulse", 96), 0, 128);
        pr.fenv = std::clamp(extractJsonInt(obj, "fenv", 64), 0, 128);
        pr.fres = std::clamp(extractJsonInt(obj, "res", 116), 0, 128);
        presets.push_back(pr);
      }
    }
  }

  // 2. Clean community Factory Presets fallback if no user bank exists
  if (presets.empty()) {
    presets = {
        {"Buzz Default",      20, 62,   0,  62,  96,  64, 116},
        {"Feedback Growl",     0, 42,  76, 100,  93,   5, 128},
        {"Acid Pluck",         0, 51,   0,   0,  96,   8, 128},
        {"Resonant Lead",     13, 44,   0,   0,  64, 128,  96},
        {"Deep Drone",         0, 70,  75,  70, 103,  11, 128},
    };
  }
}

void Plugin::applyPreset(int presetIndex) {
  if (presetIndex <= 0 || presetIndex > (int)presets.size()) {
    currentPreset = 0;
    return;
  }
  const PrimiPreset &pr = presets[presetIndex - 1];
  currentPreset = presetIndex;
  params.attack = pr.attack;
  params.decay = pr.decay;
  params.sustain = pr.sustain;
  params.release = pr.release;
  params.pwidth = pr.pwidth;
  params.fenv = pr.fenv;
  params.fres = pr.fres;
}

Plugin::Plugin(const clap_host_t *h)
    : host(h), hostParams(nullptr), sampleRate(44100.0f), currentPreset(0) {
  loadPresetBank();

  // Initialize defaults (use preset #2 if loaded, else preset #1)
  params.volume = 128;
  params.buzzMode = 1;
  params.maxVoices = 4;
  if (presets.size() >= 2) {
    applyPreset(2);
  } else if (!presets.empty()) {
    applyPreset(1);
  } else {
    params.attack = 0; params.decay = 42; params.sustain = 76;
    params.release = 100; params.pwidth = 93; params.fenv = 5; params.fres = 128;
  }

  for (int i = 0; i < MAX_VOICES; ++i) {
    voices[i].Init(sampleRate);
  }
}

Plugin::~Plugin() {}

bool Plugin::init() {
  if (host) {
    hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  }
  return true;
}

void Plugin::activate(double sr, uint32_t minFrames, uint32_t maxFrames) {
  sampleRate = (float)sr;
  mixBus.assign(std::max<uint32_t>(maxFrames, 4096), 0.0);
  for (int i = 0; i < MAX_VOICES; ++i) {
    voices[i].Init(sampleRate);
  }
}

void Plugin::deactivate() {}

int Plugin::findVoice(int note) {
  int limit = std::clamp(params.maxVoices, 1, MAX_VOICES);
  for (int i = 0; i < limit; ++i) {
    if (voices[i].midiNote == note && voices[i].IsActive())
      return i;
  }
  return -1;
}

int Plugin::allocVoice() {
  int limit = std::clamp(params.maxVoices, 1, MAX_VOICES);
  for (int i = 0; i < limit; ++i) {
    if (!voices[i].IsActive())
      return i;
  }
  int best = 0;
  double lowest = voices[0].GetAvailability();
  for (int i = 1; i < limit; ++i) {
    double avail = voices[i].GetAvailability();
    if (avail < lowest) {
      lowest = avail;
      best = i;
    }
  }
  return best;
}

void Plugin::handleNoteOn(const clap_event_note_t *event) {
  int v = allocVoice();
  if (v >= 0 && v < MAX_VOICES) {
    voices[v].Trigger(event->key, (float)event->velocity, params);
  }
}

void Plugin::handleNoteOff(const clap_event_note_t *event) {
  if (params.buzzMode)
    return;
  int v = findVoice(event->key);
  if (v != -1) {
    voices[v].Release();
  }
}

void Plugin::handleMidi(const clap_event_midi_t *event) {
  uint8_t status = event->data[0] & 0xF0;
  if (status == 0xC0) {
    // MIDI Program Change: PC 0 -> Preset 1, PC 1 -> Preset 2, etc.
    int prog = (int)event->data[1] + 1;
    if (prog >= 1 && prog <= (int)presets.size()) {
      applyPreset(prog);
      if (host && hostParams && hostParams->rescan) {
        hostParams->rescan(host, CLAP_PARAM_RESCAN_VALUES);
      }
    }
  }
}

void Plugin::handleParamValue(const clap_event_param_value_t *event) {
  int val = (int)std::lround(event->value);
  switch (event->param_id) {
  case kParamVolume:    params.volume = std::clamp(val, 0, 128); break;
  case kParamAttack:    params.attack = std::clamp(val, 0, 120); break;
  case kParamDecay:     params.decay = std::clamp(val, 0, 120); break;
  case kParamSustain:   params.sustain = std::clamp(val, 0, 128); break;
  case kParamRelease:   params.release = std::clamp(val, 0, 120); break;
  case kParamPWidth:    params.pwidth = std::clamp(val, 0, 128); break;
  case kParamFEnv:      params.fenv = std::clamp(val, 0, 128); break;
  case kParamFRes:      params.fres = std::clamp(val, 0, 128); break;
  case kParamBuzzMode:  params.buzzMode = std::clamp(val, 0, 1); break;
  case kParamMaxVoices: params.maxVoices = std::clamp(val, 1, MAX_VOICES); break;
  case kParamPreset:
    if (val != currentPreset) {
      applyPreset(val);
      if (host && hostParams && hostParams->rescan) {
        hostParams->rescan(host, CLAP_PARAM_RESCAN_VALUES);
      }
    }
    break;
  }
}

bool Plugin::getParamValue(clap_id param_id, double *value) {
  switch (param_id) {
  case kParamVolume:    *value = params.volume; return true;
  case kParamAttack:    *value = params.attack; return true;
  case kParamDecay:     *value = params.decay; return true;
  case kParamSustain:   *value = params.sustain; return true;
  case kParamRelease:   *value = params.release; return true;
  case kParamPWidth:    *value = params.pwidth; return true;
  case kParamFEnv:      *value = params.fenv; return true;
  case kParamFRes:      *value = params.fres; return true;
  case kParamBuzzMode:  *value = params.buzzMode; return true;
  case kParamMaxVoices: *value = params.maxVoices; return true;
  case kParamPreset:    *value = currentPreset; return true;
  }
  return false;
}

clap_process_status Plugin::process(const clap_process_t *process) {
  const uint32_t frames = process->frames_count;
  const uint32_t nevents = process->in_events->size(process->in_events);
  uint32_t ev_index = 0;
  uint32_t current_frame = 0;

  if (mixBus.size() < frames) {
    mixBus.resize(frames, 0.0);
  }
  std::fill_n(mixBus.data(), frames, 0.0);

  float *outL = process->audio_outputs[0].data32[0];
  float *outR = process->audio_outputs[0].data32[1];

  int limit = std::clamp(params.maxVoices, 1, MAX_VOICES);

  while (current_frame < frames) {
    uint32_t block_end = frames;

    if (ev_index < nevents) {
      const clap_event_header_t *hdr =
          process->in_events->get(process->in_events, ev_index);
      if (hdr->time < frames && hdr->time > current_frame) {
        block_end = hdr->time;
      } else if (hdr->time <= current_frame) {
        block_end = current_frame;
      }
    }

    uint32_t count = block_end - current_frame;
    if (count > 0) {
      for (int i = 0; i < limit; ++i) {
        if (voices[i].IsActive()) {
          voices[i].Process(mixBus.data() + current_frame, (int)count, params);
        }
      }
      current_frame += count;
    }

    while (ev_index < nevents) {
      const clap_event_header_t *hdr =
          process->in_events->get(process->in_events, ev_index);
      if (hdr->time > current_frame)
        break;

      if (hdr->type == CLAP_EVENT_NOTE_ON)
        handleNoteOn((const clap_event_note_t *)hdr);
      else if (hdr->type == CLAP_EVENT_NOTE_OFF)
        handleNoteOff((const clap_event_note_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI)
        handleMidi((const clap_event_midi_t *)hdr);
      else if (hdr->type == CLAP_EVENT_PARAM_VALUE)
        handleParamValue((const clap_event_param_value_t *)hdr);

      ev_index++;
    }
  }

  for (uint32_t i = 0; i < frames; ++i) {
    double sat = busSaturator.Work(mixBus[i]);
    float out = (float)(sat * (1.0 / 32768.0));
    outL[i] = out;
    outR[i] = out;
  }

  return CLAP_PROCESS_CONTINUE;
}

// Extension Glue
static uint32_t params_count(const struct clap_plugin *plugin) {
  return kParamCount;
}

static bool params_info(const struct clap_plugin *plugin, uint32_t index,
                        clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;
  strncpy(info->module, "Main", CLAP_NAME_SIZE);

  switch (index) {
  case kParamVolume:
    strncpy(info->name, "Volume", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 128; info->default_value = 128;
    break;
  case kParamAttack:
    strncpy(info->name, "Attack", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 120; info->default_value = 0;
    break;
  case kParamDecay:
    strncpy(info->name, "Decay", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 120; info->default_value = 42;
    break;
  case kParamSustain:
    strncpy(info->name, "Sustain", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 128; info->default_value = 76;
    break;
  case kParamRelease:
    strncpy(info->name, "Release", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 120; info->default_value = 100;
    break;
  case kParamPWidth:
    strncpy(info->name, "Pulse Width", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 128; info->default_value = 93;
    break;
  case kParamFEnv:
    strncpy(info->name, "Filter Env", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 128; info->default_value = 5;
    break;
  case kParamFRes:
    strncpy(info->name, "Resonance", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 128; info->default_value = 128;
    break;
  case kParamBuzzMode:
    strncpy(info->name, "Buzz Mode (Hold)", CLAP_NAME_SIZE);
    info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
    info->min_value = 0; info->max_value = 1; info->default_value = 1;
    break;
  case kParamMaxVoices:
    strncpy(info->name, "Dynamic Voices", CLAP_NAME_SIZE);
    info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
    info->min_value = 1; info->max_value = MAX_VOICES; info->default_value = 4;
    break;
  case kParamPreset:
    strncpy(info->name, "Preset Bank", CLAP_NAME_SIZE);
    info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
    info->min_value = 0;
    info->max_value = (double)p->getPresets().size();
    info->default_value = (p->getPresets().size() >= 2) ? 2.0 : 1.0;
    break;
  default:
    return false;
  }
  return true;
}

static bool params_value(const struct clap_plugin *plugin, clap_id param_id, double *value) {
  return ((Plugin *)plugin->plugin_data)->getParamValue(param_id, value);
}

static bool params_value_to_text(const struct clap_plugin *plugin, clap_id param_id,
                                 double value, char *display, uint32_t size) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  int iv = (int)std::lround(value);
  if (param_id == kParamBuzzMode) {
    snprintf(display, size, "%s", (iv ? "Buzz (No NoteOff)" : "MIDI"));
    return true;
  }
  if (param_id == kParamPreset) {
    if (iv <= 0 || iv > (int)p->getPresets().size()) {
      snprintf(display, size, "Manual");
    } else {
      snprintf(display, size, "%02d: %s", iv, p->getPresets()[iv - 1].name.c_str());
    }
    return true;
  }
  snprintf(display, size, "%d", iv);
  return true;
}

static bool params_text_to_value(const struct clap_plugin *plugin, clap_id param_id,
                                 const char *display, double *value) {
  *value = atof(display);
  return true;
}

static void params_flush(const struct clap_plugin *plugin, const clap_input_events_t *in,
                         const clap_output_events_t *out) {
  uint32_t nevents = in->size(in);
  Plugin *p = (Plugin *)plugin->plugin_data;
  for (uint32_t i = 0; i < nevents; ++i) {
    const clap_event_header_t *hdr = in->get(in, i);
    if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
      p->handleParamValue((const clap_event_param_value_t *)hdr);
    } else if (hdr->type == CLAP_EVENT_MIDI) {
      p->handleMidi((const clap_event_midi_t *)hdr);
    }
  }
}

static const clap_plugin_params_t extensions_params = {
    .count = params_count,
    .get_info = params_info,
    .get_value = params_value,
    .value_to_text = params_value_to_text,
    .text_to_value = params_text_to_value,
    .flush = params_flush};

static const clap_plugin_note_ports_t extensions_note_ports = {
    .count = [](const clap_plugin_t *plugin, bool is_input) -> uint32_t {
      return is_input ? 1 : 0;
    },
    .get = [](const clap_plugin_t *plugin, uint32_t index, bool is_input,
              clap_note_port_info_t *info) -> bool {
      if (!is_input || index > 0)
        return false;
      info->id = 0;
      info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
      info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
      strncpy(info->name, "Note In", CLAP_NAME_SIZE);
      return true;
    }};

static const clap_plugin_audio_ports_t extensions_audio_ports = {
    .count = [](const clap_plugin_t *plugin, bool is_input) -> uint32_t {
      return is_input ? 0 : 1;
    },
    .get = [](const clap_plugin_t *plugin, uint32_t index, bool is_input,
              clap_audio_port_info_t *info) -> bool {
      if (is_input || index > 0)
        return false;
      info->id = 0;
      strncpy(info->name, "Stereo Out", CLAP_NAME_SIZE);
      info->flags = CLAP_AUDIO_PORT_IS_MAIN;
      info->channel_count = 2;
      info->port_type = CLAP_PORT_STEREO;
      return true;
    }};

bool Plugin::stateSave(const clap_ostream_t *stream) {
  uint32_t version = 2;
  if (stream->write(stream, &version, sizeof(version)) != sizeof(version))
    return false;
  if (stream->write(stream, &params, sizeof(PrimiFun::PrimiParams)) !=
      sizeof(PrimiFun::PrimiParams))
    return false;
  return true;
}

bool Plugin::stateLoad(const clap_istream_t *stream) {
  uint32_t version;
  if (stream->read(stream, &version, sizeof(version)) != sizeof(version))
    return false;
  if (version == 1) {
    int old[8];
    if (stream->read(stream, old, sizeof(old)) != sizeof(old))
      return false;
    params.volume = old[0]; params.attack = old[1]; params.decay = old[2];
    params.sustain = old[3]; params.release = old[4]; params.pwidth = std::min(old[5], 128);
    params.fenv = old[6]; params.fres = old[7];
    params.buzzMode = 1; params.maxVoices = 4;
    currentPreset = 0;
    return true;
  }
  if (version != 2)
    return false;
  if (stream->read(stream, &params, sizeof(PrimiFun::PrimiParams)) !=
      sizeof(PrimiFun::PrimiParams))
    return false;
  currentPreset = 0;
  return true;
}

static bool state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
  return ((Plugin *)plugin->plugin_data)->stateSave(stream);
}
static bool state_load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
  return ((Plugin *)plugin->plugin_data)->stateLoad(stream);
}
static const clap_plugin_state_t extensions_state = {.save = state_save, .load = state_load};

const void *Plugin::getExtension(const char *id) {
  if (strcmp(id, CLAP_EXT_PARAMS) == 0)
    return &extensions_params;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0)
    return &extensions_note_ports;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0)
    return &extensions_audio_ports;
  if (strcmp(id, CLAP_EXT_STATE) == 0)
    return &extensions_state;
  return nullptr;
}

const clap_plugin_descriptor_t Plugin::descriptor = {
    .clap_version = CLAP_VERSION_INIT,
    .id = "org.buzzmachines.primifun",
    .name = "PrimiFun",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "2.1.0",
    .description = "Geonik's PrimiFun CLAP Port (4-voice Dynamic, 96kHz calibrated, JSON Preset Bank & Program Change)",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_INSTRUMENT, "synthesizer", nullptr}};

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *factory,
                                          const clap_host_t *host,
                                          const char *plugin_id) {
  if (strcmp(plugin_id, Plugin::descriptor.id) != 0)
    return nullptr;
  Plugin *p = new Plugin(host);
  clap_plugin_t *cp = new clap_plugin_t;
  cp->desc = &Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) -> bool { return ((Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) -> bool {
    ((Plugin *)p->plugin_data)->activate(sr, min, max);
    return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *p) -> bool { return true; };
  cp->stop_processing = [](const clap_plugin_t *p) {};
  cp->reset = [](const clap_plugin_t *p) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *process) -> clap_process_status {
    return ((Plugin *)p->plugin_data)->process(process);
  };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) -> const void * {
    return ((Plugin *)p->plugin_data)->getExtension(id);
  };
  cp->on_main_thread = [](const clap_plugin_t *p) {};
  return cp;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *f) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *f, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  if (strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0)
    return &plugin_factory;
  return nullptr;
}

extern "C" bool clap_init(const char *p) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {.clap_version = CLAP_VERSION_INIT,
                                        .init = clap_init,
                                        .deinit = clap_deinit,
                                        .get_factory = get_factory};
