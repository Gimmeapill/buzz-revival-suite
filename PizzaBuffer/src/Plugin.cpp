#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace PizzaBuffer {

enum ParamIds {
  kParamBufferLength = 0,
  kParamRepeat,
  kParamReverse,
  kParamSilent,
  kParamFade,
  kParamWetGain,
  kParamDryThru,
  kParamDryGain,
  kParamResetCycle,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamCount
};

static const std::vector<std::string> kPizzaKeys = {
    "bufferLength", "repeat", "reverse", "silent", "fade", "wetGain", "dryThru", "dryGain"
};

static const char *kBufLenNames[7] = {
    "1/8 tick", "1/4 tick", "1/2 tick", "1 tick", "2 tick", "3 tick", "4 tick"
};

// In Jeskola Buzz default TPB=4 (4 ticks per beat):
// 1 tick = 0.25 beats (16th note), 4 ticks = 1.0 beat (quarter note)
static const double kBufLenBeats[7] = {
    0.03125, 0.0625, 0.125, 0.25, 0.5, 0.75, 1.0
};

static const char *kReverseNames[4] = {
    "No Rev.", "All", "Even", "Odd"
};

static const char *kSilentNames[3] = {
    "No Silent", "Even", "Odd"
};

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  return {
      {"Classic 16th Stutter",   {{"bufferLength", 3}, {"repeat", 4}, {"reverse", 0}, {"silent", 0}, {"fade",  0}, {"wetGain", 100}, {"dryThru", 1}, {"dryGain",  0}}},
      {"Techno Roll (1/2 Tick)", {{"bufferLength", 2}, {"repeat", 4}, {"reverse", 0}, {"silent", 0}, {"fade",  0}, {"wetGain", 100}, {"dryThru", 0}, {"dryGain",  0}}},
      {"Reverse Ping-Pong",      {{"bufferLength", 3}, {"repeat", 4}, {"reverse", 2}, {"silent", 0}, {"fade", 30}, {"wetGain", 100}, {"dryThru", 1}, {"dryGain",  0}}},
      {"Gated Chop",             {{"bufferLength", 2}, {"repeat", 8}, {"reverse", 0}, {"silent", 2}, {"fade",  0}, {"wetGain", 100}, {"dryThru", 1}, {"dryGain",  0}}},
      {"Glitch Fade (1/4 Tick)", {{"bufferLength", 1}, {"repeat", 8}, {"reverse", 1}, {"silent", 0}, {"fade", 85}, {"wetGain", 100}, {"dryThru", 1}, {"dryGain", 25}}},
  };
}

int Plugin::computeTargetBufSamples(double bpm) const {
  double safeBpm = std::clamp(bpm, 20.0, 400.0);
  double beats = kBufLenBeats[std::clamp(params.bufferLength, 0, 6)];
  int samps = (int)std::lround(sampleRate * (60.0 / safeBpm) * beats);
  return std::clamp(samps, 32, kMaxBufSamples);
}

void Plugin::resetCycle() {
  inRepeat = false;
  pos = 0;
  repIndex = 0;
}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  return {
      {"bufferLength", params.bufferLength}, {"repeat", params.repeat},
      {"reverse", params.reverse},           {"silent", params.silent},
      {"fade", params.fade},                 {"wetGain", params.wetGain},
      {"dryThru", params.dryThru},           {"dryGain", params.dryGain}
  };
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) hostParams->rescan(host, flags);
}

void Plugin::applyPreset(int oneBasedIdx) {
  const auto *pr = bank.at(oneBasedIdx);
  if (!pr) { currentPreset = 0; return; }
  currentPreset = oneBasedIdx;
  params.bufferLength = std::clamp(pr->get("bufferLength", 3), 0, 6);
  params.repeat       = std::clamp(pr->get("repeat", 4), 0, 16);
  params.reverse      = std::clamp(pr->get("reverse", 0), 0, 3);
  params.silent       = std::clamp(pr->get("silent", 0), 0, 2);
  params.fade         = std::clamp(pr->get("fade", 0), 0, 100);
  params.wetGain      = std::clamp(pr->get("wetGain", 100), 0, 100);
  params.dryThru      = std::clamp(pr->get("dryThru", 1), 0, 1);
  params.dryGain      = std::clamp(pr->get("dryGain", 0), 0, 100);
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("PizzaBuffer") {
  bufL.assign(kMaxBufSamples, 0.0f);
  bufR.assign(kMaxBufSamples, 0.0f);
  bank.load(getFactoryPresets(), kPizzaKeys);
  if (bank.count() > 0) applyPreset(1);
}

Plugin::~Plugin() {}

bool Plugin::init() {
  if (host) hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  return true;
}

void Plugin::activate(double sr, uint32_t, uint32_t) {
  sampleRate = std::max(8000.0, sr);
  std::fill(bufL.begin(), bufL.end(), 0.0f);
  std::fill(bufR.begin(), bufR.end(), 0.0f);
  capturedLen = computeTargetBufSamples(120.0);
  resetCycle();
}

void Plugin::deactivate() {}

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
  case kParamBufferLength: params.bufferLength = std::clamp(val, 0, 6); break;
  case kParamRepeat:       params.repeat = std::clamp(val, 0, 16); break;
  case kParamReverse:      params.reverse = std::clamp(val, 0, 3); break;
  case kParamSilent:       params.silent = std::clamp(val, 0, 2); break;
  case kParamFade:         params.fade = std::clamp(val, 0, 100); break;
  case kParamWetGain:      params.wetGain = std::clamp(val, 0, 100); break;
  case kParamDryThru:      params.dryThru = std::clamp(val, 0, 1); break;
  case kParamDryGain:      params.dryGain = std::clamp(val, 0, 100); break;
  case kParamResetCycle:
    if (val >= 1) {
      resetCycle();
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    break;
  case kParamPreset:
    if (val != currentPreset) {
      applyPreset(val);
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    break;
  case kParamSaveOverwrite:
    if (val >= 1 && currentPreset >= 1) {
      bank.saveOverwrite(currentPreset, captureCurrentValues());
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    break;
  case kParamSaveNew:
    if (val >= 1) {
      currentPreset = bank.saveAsNew(captureCurrentValues());
      rescanHost(CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT | CLAP_PARAM_RESCAN_INFO);
    }
    break;
  case kParamReloadBank:
    if (val >= 1) {
      bank.reload();
      if (currentPreset > bank.count()) currentPreset = bank.count();
      rescanHost(CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT | CLAP_PARAM_RESCAN_INFO);
    }
    break;
  }
}

bool Plugin::getParamValue(clap_id param_id, double *value) {
  switch (param_id) {
  case kParamBufferLength:  *value = params.bufferLength; return true;
  case kParamRepeat:        *value = params.repeat; return true;
  case kParamReverse:       *value = params.reverse; return true;
  case kParamSilent:        *value = params.silent; return true;
  case kParamFade:          *value = params.fade; return true;
  case kParamWetGain:       *value = params.wetGain; return true;
  case kParamDryThru:       *value = params.dryThru; return true;
  case kParamDryGain:       *value = params.dryGain; return true;
  case kParamResetCycle:    *value = 0.0; return true;
  case kParamPreset:        *value = currentPreset; return true;
  case kParamSaveOverwrite: *value = 0.0; return true;
  case kParamSaveNew:       *value = 0.0; return true;
  case kParamReloadBank:    *value = 0.0; return true;
  }
  return false;
}

clap_process_status Plugin::process(const clap_process_t *process) {
  const uint32_t frames = process->frames_count;
  const uint32_t nevents = process->in_events->size(process->in_events);
  uint32_t ev_index = 0;

  const float *inL = process->audio_inputs[0].data32[0];
  const float *inR = process->audio_inputs[0].data32[1];
  float *outL = process->audio_outputs[0].data32[0];
  float *outR = process->audio_outputs[0].data32[1];

  double bpm = 120.0;
  if (process->transport && (process->transport->flags & CLAP_TRANSPORT_HAS_TEMPO)) {
    bpm = process->transport->tempo;
  }

  // ~1.5 ms micro-declick ramp at slice edges
  const int fadeEdge = std::max(8, (int)(sampleRate * 0.0015));

  for (uint32_t i = 0; i < frames; ++i) {
    while (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time > i) break;
      if (hdr->type == CLAP_EVENT_PARAM_VALUE) handleParamValue((const clap_event_param_value_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI) handleMidi((const clap_event_midi_t *)hdr);
      ev_index++;
    }

    const int targetLen = computeTargetBufSamples(bpm);
    const float wetG = params.wetGain * 0.01f;
    const float dryG = params.dryGain * 0.01f;

    float wL = 0.0f;
    float wR = 0.0f;

    if (params.repeat <= 0) {
      // No repetitions: pass through at wetGain and stay ready to capture
      inRepeat = false;
      pos = 0;
      repIndex = 0;
      wL = inL[i];
      wR = inR[i];
    } else if (!inRepeat) {
      // Capture phase: record slice of length targetLen
      if (pos < kMaxBufSamples) {
        bufL[pos] = inL[i];
        bufR[pos] = inR[i];
      }
      if (params.dryThru) {
        // Continuous mode: pass live audio during capture with no pause
        wL = inL[i];
        wR = inR[i];
      } else {
        // Pause mode: wet output stays silent for X ticks while capturing
        wL = 0.0f;
        wR = 0.0f;
      }
      pos++;
      if (pos >= targetLen) {
        capturedLen = targetLen;
        inRepeat = true;
        pos = 0;
        repIndex = 0;
      }
    } else {
      // Repeat phase: dynamically honor live Buffer Length changes for stutter rolls
      int playLen = std::min(targetLen, capturedLen);
      if (playLen < 32) playLen = 32;
      if (pos >= playLen) pos = 0;

      int oneBasedRep = repIndex + 1; // 1..repeat
      bool isSilent = (params.silent == 1 && (oneBasedRep % 2 == 0)) ||
                      (params.silent == 2 && (oneBasedRep % 2 == 1));
      if (!isSilent) {
        bool isRev = (params.reverse == 1) ||
                     (params.reverse == 2 && (oneBasedRep % 2 == 0)) ||
                     (params.reverse == 3 && (oneBasedRep % 2 == 1));
        int readIdx = isRev ? (playLen - 1 - pos) : pos;
        readIdx = std::clamp(readIdx, 0, kMaxBufSamples - 1);

        // Fade attenuation across repetitions (0% = constant volume, 100% = full decay)
        float fadeNorm = params.fade * 0.01f;
        float repGain = 1.0f - fadeNorm * ((float)repIndex / (float)std::max(1, params.repeat));

        // Micro edge ramp to avoid harsh discontinuities at stutter slice boundaries
        int edge = std::min(fadeEdge, playLen / 4);
        float env = 1.0f;
        if (edge > 1) {
          if (pos < edge) env = (float)pos / (float)edge;
          else if (pos > playLen - edge) env = (float)(playLen - pos) / (float)edge;
        }

        float g = repGain * env;
        wL = bufL[readIdx] * g;
        wR = bufR[readIdx] * g;
      }

      pos++;
      if (pos >= playLen) {
        pos = 0;
        repIndex++;
        if (repIndex >= params.repeat) {
          inRepeat = false;
          repIndex = 0;
        }
      }
    }

    outL[i] = inL[i] * dryG + wL * wetG;
    outR[i] = inR[i] * dryG + wR * wetG;
  }

  return CLAP_PROCESS_CONTINUE;
}

bool Plugin::stateSave(const clap_ostream_t *stream) {
  uint32_t ver = 1;
  if (stream->write(stream, &ver, sizeof(ver)) != sizeof(ver)) return false;
  return stream->write(stream, &params, sizeof(Params)) == sizeof(Params);
}

bool Plugin::stateLoad(const clap_istream_t *stream) {
  uint32_t ver = 0;
  if (stream->read(stream, &ver, sizeof(ver)) != sizeof(ver)) return false;
  if (ver != 1) return false;
  if (stream->read(stream, &params, sizeof(Params)) != sizeof(Params)) return false;
  currentPreset = 0;
  return true;
}

static uint32_t params_count(const struct clap_plugin *) { return kParamCount; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;
  strncpy(info->module, index >= kParamPreset ? "Presets" : "Buffer", CLAP_NAME_SIZE);

  switch (index) {
  case kParamBufferLength:  strncpy(info->name, "Buffer Length", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 6; info->default_value = 3; return true;
  case kParamRepeat:        strncpy(info->name, "Repeat", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 16; info->default_value = 4; return true;
  case kParamReverse:       strncpy(info->name, "Reverse", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 3; info->default_value = 0; return true;
  case kParamSilent:        strncpy(info->name, "Silent", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 2; info->default_value = 0; return true;
  case kParamFade:          strncpy(info->name, "Fade", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE; info->min_value = 0; info->max_value = 100; info->default_value = 0; return true;
  case kParamWetGain:       strncpy(info->name, "Wet Gain", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE; info->min_value = 0; info->max_value = 100; info->default_value = 100; return true;
  case kParamDryThru:       strncpy(info->name, "Dry Thru", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 1; return true;
  case kParamDryGain:       strncpy(info->name, "Dry Gain", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE; info->min_value = 0; info->max_value = 100; info->default_value = 0; return true;
  case kParamResetCycle:    strncpy(info->name, "Reset Cycle", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamPreset:        strncpy(info->name, "Preset Bank", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = (double)BuzzRevival::PresetBank::kMaxPresets; info->default_value = p->presetBank().count() > 0 ? 1.0 : 0.0; return true;
  case kParamSaveOverwrite: strncpy(info->name, "Save Overwrite", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamSaveNew:       strncpy(info->name, "Save As New", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamReloadBank:    strncpy(info->name, "Reload Bank", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  }
  return false;
}

static bool params_value(const struct clap_plugin *plugin, clap_id param_id, double *value) {
  return ((Plugin *)plugin->plugin_data)->getParamValue(param_id, value);
}

static bool params_value_to_text(const struct clap_plugin *plugin, clap_id param_id,
                                 double value, char *display, uint32_t size) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  int iv = (int)std::lround(value);
  switch (param_id) {
  case kParamBufferLength:
    snprintf(display, size, "%s", kBufLenNames[std::clamp(iv, 0, 6)]);
    return true;
  case kParamRepeat:
    snprintf(display, size, "%d", std::clamp(iv, 0, 16));
    return true;
  case kParamReverse:
    snprintf(display, size, "%s", kReverseNames[std::clamp(iv, 0, 3)]);
    return true;
  case kParamSilent:
    snprintf(display, size, "%s", kSilentNames[std::clamp(iv, 0, 2)]);
    return true;
  case kParamFade:
  case kParamWetGain:
  case kParamDryGain:
    snprintf(display, size, "%d %%", std::clamp(iv, 0, 100));
    return true;
  case kParamDryThru:
    snprintf(display, size, "%s", iv ? "1 (Continuous)" : "0 (Pause)");
    return true;
  case kParamPreset: {
    const auto *pr = p->presetBank().at(iv);
    if (!pr) snprintf(display, size, "Manual");
    else snprintf(display, size, "%02d: %s", iv, pr->name.c_str());
    return true;
  }
  case kParamResetCycle:
  case kParamSaveOverwrite:
  case kParamSaveNew:
  case kParamReloadBank:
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

static const clap_plugin_audio_ports_t audio_ports_extension = {
    .count = [](const clap_plugin_t *, bool) -> uint32_t { return 1; },
    .get = [](const clap_plugin_t *, uint32_t index, bool is_input, clap_audio_port_info_t *info) -> bool {
      if (index > 0) return false;
      info->id = 0;
      strncpy(info->name, is_input ? "Stereo In" : "Stereo Out", CLAP_NAME_SIZE);
      info->flags = CLAP_AUDIO_PORT_IS_MAIN;
      info->channel_count = 2;
      info->port_type = CLAP_PORT_STEREO;
      return true;
    }};

static const clap_plugin_note_ports_t note_ports_extension = {
    .count = [](const clap_plugin_t *, bool is_input) -> uint32_t { return is_input ? 1 : 0; },
    .get = [](const clap_plugin_t *, uint32_t index, bool is_input, clap_note_port_info_t *info) -> bool {
      if (!is_input || index > 0) return false;
      info->id = 0;
      strncpy(info->name, "MIDI In (Program Change)", CLAP_NAME_SIZE);
      info->supported_dialects = CLAP_NOTE_DIALECT_MIDI;
      info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
      return true;
    }};

static const clap_plugin_state_t state_extension = {
    .save = [](const clap_plugin_t *p, const clap_ostream_t *s) { return ((Plugin *)p->plugin_data)->stateSave(s); },
    .load = [](const clap_plugin_t *p, const clap_istream_t *s) { return ((Plugin *)p->plugin_data)->stateLoad(s); }};

const void *Plugin::getExtension(const char *id) {
  if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &params_extension;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports_extension;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0) return &note_ports_extension;
  if (strcmp(id, CLAP_EXT_STATE) == 0) return &state_extension;
  return nullptr;
}

const clap_plugin_descriptor_t Plugin::descriptor = {
    .clap_version = CLAP_VERSION_INIT,
    .id = "org.buzzmachines.pizzabuffer",
    .name = "PizzaBuffer",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "1.0.0",
    .description = "Clean-sheet CLAP reimplementation of DedaCode PizzaBuffer v2 stereo beat-repeat/stutter effect",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_GLITCH, CLAP_PLUGIN_FEATURE_STEREO, nullptr}};

} // namespace PizzaBuffer

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *, const clap_host_t *host, const char *plugin_id) {
  if (strcmp(plugin_id, PizzaBuffer::Plugin::descriptor.id) != 0) return nullptr;
  auto *p = new PizzaBuffer::Plugin(host);
  auto *cp = new clap_plugin_t;
  cp->desc = &PizzaBuffer::Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) { return ((PizzaBuffer::Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (PizzaBuffer::Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) {
    ((PizzaBuffer::Plugin *)p->plugin_data)->activate(sr, min, max); return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((PizzaBuffer::Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *) { return true; };
  cp->stop_processing = [](const clap_plugin_t *) {};
  cp->reset = [](const clap_plugin_t *) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *pt) { return ((PizzaBuffer::Plugin *)p->plugin_data)->process(pt); };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) { return ((PizzaBuffer::Plugin *)p->plugin_data)->getExtension(id); };
  cp->on_main_thread = [](const clap_plugin_t *) {};
  return cp;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &PizzaBuffer::Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  return strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : nullptr;
}
extern "C" bool clap_init(const char *) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clap_init, clap_deinit, get_factory};
