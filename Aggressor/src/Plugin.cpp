#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static const std::vector<std::string> kAggKeys = {
    "osc", "cutoff", "res", "envmod", "decay", "accent", "finetune", "volume"
};

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  return {
      {"Classic Acid Saw", {{"osc", 0}, {"cutoff", 140}, {"res", 105}, {"envmod", 110}, {"decay", 48}, {"accent",  96}, {"finetune", 100}, {"volume", 100}}},
      {"Squelch Square",   {{"osc", 1}, {"cutoff", 174}, {"res", 115}, {"envmod", 128}, {"decay", 32}, {"accent",  96}, {"finetune", 100}, {"volume", 100}}},
      {"Deep Sub Bass",    {{"osc", 0}, {"cutoff",  80}, {"res",  40}, {"envmod",  70}, {"decay", 64}, {"accent",  64}, {"finetune", 100}, {"volume", 120}}},
      {"Screaming 303",    {{"osc", 0}, {"cutoff", 157}, {"res", 128}, {"envmod", 128}, {"decay", 40}, {"accent", 128}, {"finetune", 100}, {"volume", 100}}},
      {"Hollow Acid",      {{"osc", 1}, {"cutoff", 203}, {"res", 104}, {"envmod", 128}, {"decay", 16}, {"accent",  80}, {"finetune", 100}, {"volume", 100}}},
  };
}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  return {
      {"osc", params.oscType}, {"cutoff", params.cutoff}, {"res", params.resonance},
      {"envmod", params.envMod}, {"decay", params.decay}, {"accent", params.accentLevel},
      {"finetune", params.fineTune}, {"volume", params.volume}
  };
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) {
    hostParams->rescan(host, flags);
  }
}

void Plugin::applyPreset(int presetIndex) {
  const auto *pr = bank.at(presetIndex);
  if (!pr) {
    currentPreset = 0;
    return;
  }
  currentPreset = presetIndex;
  params.oscType = std::clamp(pr->get("osc", 0), 0, 1);
  params.cutoff = std::clamp(pr->get("cutoff", 120), 0, 240);
  params.resonance = std::clamp(pr->get("res", 64), 0, 128);
  params.envMod = std::clamp(pr->get("envmod", 64), 0, 128);
  params.decay = std::clamp(pr->get("decay", 64), 0, 128);
  params.accentLevel = std::clamp(pr->get("accent", 64), 0, 128);
  params.fineTune = std::clamp(pr->get("finetune", 100), 0, 200);
  params.volume = std::clamp(pr->get("volume", 100), 0, 200);
  updateVoiceParams();
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("Aggressor") {
  bank.load(getFactoryPresets(), kAggKeys);
  if (bank.count() > 0) applyPreset(1);
}

Plugin::~Plugin() {}

bool Plugin::init() {
  if (host) hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  return true;
}

void Plugin::activate(double sr, uint32_t minFrames, uint32_t maxFrames) {
  sampleRate = (float)sr;
  heldNotes.clear();
  voice.setSampleRate(sampleRate);
  voice.reset();
  updateVoiceParams();
}

void Plugin::deactivate() { heldNotes.clear(); }

clap_process_status Plugin::process(const clap_process_t *process) {
  const uint32_t frames = process->frames_count;
  const uint32_t nevents = process->in_events->size(process->in_events);
  uint32_t ev_index = 0;
  uint32_t current_frame = 0;

  float *outL = process->audio_outputs[0].data32[0];
  float *outR = process->audio_outputs[0].data32[1];
  std::memset(outL, 0, frames * sizeof(float));
  std::memset(outR, 0, frames * sizeof(float));

  while (current_frame < frames) {
    uint32_t block_end = frames;
    if (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time < frames && hdr->time > current_frame) block_end = hdr->time;
      else if (hdr->time <= current_frame) block_end = current_frame;
    }

    uint32_t process_count = block_end - current_frame;
    if (process_count > 0) {
      voice.process(outL + current_frame, outR + current_frame, (int)process_count);
      current_frame += process_count;
    }

    while (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time > current_frame) break;
      if (hdr->type == CLAP_EVENT_NOTE_ON) handleNoteOn((const clap_event_note_t *)hdr);
      else if (hdr->type == CLAP_EVENT_NOTE_OFF) handleNoteOff((const clap_event_note_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI) handleMidi((const clap_event_midi_t *)hdr);
      else if (hdr->type == CLAP_EVENT_PARAM_VALUE) handleParamValue((const clap_event_param_value_t *)hdr);
      ev_index++;
    }
  }
  return CLAP_PROCESS_CONTINUE;
}

void Plugin::handleNoteOn(const clap_event_note_t *event) {
  if (event->velocity <= 0.0) { handleNoteOff(event); return; }
  bool legato = !heldNotes.empty();
  heldNotes.erase(std::remove(heldNotes.begin(), heldNotes.end(), (int)event->key), heldNotes.end());
  heldNotes.push_back((int)event->key);
  voice.trigger((int)event->key, (float)event->velocity, legato);
}

void Plugin::handleNoteOff(const clap_event_note_t *event) {
  heldNotes.erase(std::remove(heldNotes.begin(), heldNotes.end(), (int)event->key), heldNotes.end());
  if (heldNotes.empty()) voice.release();
}

void Plugin::handleMidi(const clap_event_midi_t *event) {
  if ((event->data[0] & 0xF0) == 0xC0) {
    int prog = (int)event->data[1] + 1;
    if (prog >= 1 && prog <= bank.count()) {
      applyPreset(prog);
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
  }
}

void Plugin::handleParamValue(const clap_event_param_value_t *event) {
  int val = (int)std::lround(event->value);
  switch (event->param_id) {
  case kParamOscType:     params.oscType = std::clamp(val, 0, 1); break;
  case kParamCutoff:      params.cutoff = std::clamp(val, 0, 240); break;
  case kParamResonance:   params.resonance = std::clamp(val, 0, 128); break;
  case kParamEnvMod:      params.envMod = std::clamp(val, 0, 128); break;
  case kParamDecay:       params.decay = std::clamp(val, 0, 128); break;
  case kParamAccentLevel: params.accentLevel = std::clamp(val, 0, 128); break;
  case kParamFineTune:    params.fineTune = std::clamp(val, 0, 200); break;
  case kParamVolume:      params.volume = std::clamp(val, 0, 200); break;
  case kParamPreset:
    if (val != currentPreset) {
      applyPreset(val);
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    return;
  case kParamSaveOverwrite:
    if (val >= 1 && currentPreset >= 1) {
      bank.saveOverwrite(currentPreset, captureCurrentValues());
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    return;
  case kParamSaveNew:
    if (val >= 1) {
      currentPreset = bank.saveAsNew(captureCurrentValues());
      rescanHost(CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT | CLAP_PARAM_RESCAN_INFO);
    }
    return;
  case kParamReloadBank:
    if (val >= 1) {
      bank.reload();
      if (currentPreset > bank.count()) currentPreset = bank.count();
      rescanHost(CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT | CLAP_PARAM_RESCAN_INFO);
    }
    return;
  }
  updateVoiceParams();
}

void Plugin::updateVoiceParams() { voice.updateParams(params); }

bool Plugin::stateSave(const clap_ostream_t *stream) {
  uint32_t version = 2;
  if (stream->write(stream, &version, sizeof(version)) != sizeof(version)) return false;
  return stream->write(stream, &params, sizeof(Aggressor::Parameters)) == sizeof(Aggressor::Parameters);
}

bool Plugin::stateLoad(const clap_istream_t *stream) {
  uint32_t version = 0;
  if (stream->read(stream, &version, sizeof(version)) != sizeof(version)) return false;
  if (version != 2) return false;
  if (stream->read(stream, &params, sizeof(Aggressor::Parameters)) == sizeof(Aggressor::Parameters)) {
    currentPreset = 0;
    updateVoiceParams();
    return true;
  }
  return false;
}

bool Plugin::getParamValue(clap_id param_id, double *value) {
  switch (param_id) {
  case kParamOscType:       *value = (double)params.oscType; return true;
  case kParamCutoff:        *value = (double)params.cutoff; return true;
  case kParamResonance:     *value = (double)params.resonance; return true;
  case kParamEnvMod:        *value = (double)params.envMod; return true;
  case kParamDecay:         *value = (double)params.decay; return true;
  case kParamAccentLevel:   *value = (double)params.accentLevel; return true;
  case kParamFineTune:      *value = (double)params.fineTune; return true;
  case kParamVolume:        *value = (double)params.volume; return true;
  case kParamPreset:        *value = (double)currentPreset; return true;
  case kParamSaveOverwrite: *value = 0.0; return true;
  case kParamSaveNew:       *value = 0.0; return true;
  case kParamReloadBank:    *value = 0.0; return true;
  }
  return false;
}

static uint32_t params_count(const struct clap_plugin *) { return kParamCount; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;
  strncpy(info->module, index >= kParamPreset ? "Presets" : "Main", CLAP_NAME_SIZE);

  switch (index) {
  case kParamOscType:     strncpy(info->name, "Osc Type", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 0; info->flags |= CLAP_PARAM_IS_STEPPED; break;
  case kParamCutoff:      strncpy(info->name, "Cutoff", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 140; break;
  case kParamResonance:   strncpy(info->name, "Resonance", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 105; break;
  case kParamEnvMod:      strncpy(info->name, "Env Mod", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 110; break;
  case kParamDecay:       strncpy(info->name, "Decay", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 48; break;
  case kParamAccentLevel: strncpy(info->name, "Accent", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 96; break;
  case kParamFineTune:    strncpy(info->name, "Fine Tune", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 200; info->default_value = 100; break;
  case kParamVolume:      strncpy(info->name, "Volume", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 200; info->default_value = 100; break;
  case kParamPreset:      strncpy(info->name, "Preset Bank", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = (double)BuzzRevival::PresetBank::kMaxPresets; info->default_value = p->presetBank().count() > 0 ? 1.0 : 0.0; break;
  case kParamSaveOverwrite: strncpy(info->name, "Save Overwrite", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; break;
  case kParamSaveNew:     strncpy(info->name, "Save As New", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; break;
  case kParamReloadBank:  strncpy(info->name, "Reload Bank", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; break;
  default: return false;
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
  if (param_id == kParamOscType) { snprintf(display, size, "%s", iv ? "Square" : "Saw"); return true; }
  if (param_id == kParamPreset) {
    const auto *pr = p->presetBank().at(iv);
    if (!pr) snprintf(display, size, "Manual");
    else snprintf(display, size, "%02d: %s", iv, pr->name.c_str());
    return true;
  }
  if (param_id == kParamSaveOverwrite || param_id == kParamSaveNew || param_id == kParamReloadBank) {
    snprintf(display, size, "%s", iv ? "Trigger" : "Ready");
    return true;
  }
  snprintf(display, size, "%d", iv);
  return true;
}

static bool params_text_to_value(const struct clap_plugin *, clap_id, const char *display, double *value) {
  *value = atof(display);
  return true;
}

static void params_flush(const struct clap_plugin *plugin, const clap_input_events_t *in, const clap_output_events_t *) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  uint32_t n = in->size(in);
  for (uint32_t i = 0; i < n; ++i) {
    const clap_event_header_t *hdr = in->get(in, i);
    if (hdr->type == CLAP_EVENT_PARAM_VALUE) p->handleParamValue((const clap_event_param_value_t *)hdr);
    else if (hdr->type == CLAP_EVENT_MIDI) p->handleMidi((const clap_event_midi_t *)hdr);
  }
}

static const clap_plugin_params_t params_extension = {
    .count = params_count, .get_info = params_info, .get_value = params_value,
    .value_to_text = params_value_to_text, .text_to_value = params_text_to_value, .flush = params_flush};

static const clap_plugin_note_ports_t note_ports_extension = {
    .count = [](const clap_plugin_t *, bool is_input) -> uint32_t { return is_input ? 1 : 0; },
    .get = [](const clap_plugin_t *, uint32_t index, bool is_input, clap_note_port_info_t *info) -> bool {
      if (!is_input || index > 0) return false;
      info->id = 0;
      strncpy(info->name, "Note Input", CLAP_NAME_SIZE);
      info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
      info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
      return true;
    }};

static const clap_plugin_audio_ports_t audio_ports_extension = {
    .count = [](const clap_plugin_t *, bool is_input) -> uint32_t { return is_input ? 0 : 1; },
    .get = [](const clap_plugin_t *, uint32_t index, bool is_input, clap_audio_port_info_t *info) -> bool {
      if (is_input || index > 0) return false;
      info->id = 0;
      strncpy(info->name, "Stereo Out", CLAP_NAME_SIZE);
      info->flags = CLAP_AUDIO_PORT_IS_MAIN;
      info->channel_count = 2;
      info->port_type = CLAP_PORT_STEREO;
      return true;
    }};

static const clap_plugin_state_t state_extension = {
    .save = [](const clap_plugin_t *p, const clap_ostream_t *s) { return ((Plugin *)p->plugin_data)->stateSave(s); },
    .load = [](const clap_plugin_t *p, const clap_istream_t *s) { return ((Plugin *)p->plugin_data)->stateLoad(s); }};

const void *Plugin::getExtension(const char *id) {
  if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &params_extension;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0) return &note_ports_extension;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports_extension;
  if (strcmp(id, CLAP_EXT_STATE) == 0) return &state_extension;
  return nullptr;
}

const clap_plugin_descriptor_t Plugin::descriptor = {
    .clap_version = CLAP_VERSION_INIT,
    .id = "org.buzzmachines.aggressor",
    .name = "Aggressor",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "2.1.0",
    .description = "Oomek Aggressor 303 CLAP Port (96kHz calibrated, exact Q squelch, legato slide, Snapshot Preset Bank)",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, "mono", "acid", nullptr}};

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *, const clap_host_t *host, const char *plugin_id) {
  if (strcmp(plugin_id, Plugin::descriptor.id) != 0) return nullptr;
  Plugin *p = new Plugin(host);
  clap_plugin_t *cp = new clap_plugin_t;
  cp->desc = &Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) { return ((Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) {
    ((Plugin *)p->plugin_data)->activate(sr, min, max); return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *) { return true; };
  cp->stop_processing = [](const clap_plugin_t *) {};
  cp->reset = [](const clap_plugin_t *) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *pt) { return ((Plugin *)p->plugin_data)->process(pt); };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) { return ((Plugin *)p->plugin_data)->getExtension(id); };
  cp->on_main_thread = [](const clap_plugin_t *) {};
  return cp;
}

const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  return strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : nullptr;
}
extern "C" bool clap_init(const char *) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clap_init, clap_deinit, get_factory};
