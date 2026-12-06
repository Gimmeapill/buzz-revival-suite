#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace rIDMa {

enum ParamIds {
  kParamLength = 0,
  kParamCount,
  kParamReverse,
  kParamCrossfade,
  kParamRepeat,
  kParamSilence,
  kParamTempoSync,
  kParamMix,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamTotal
};

static const std::vector<std::string> kRidmaKeys = {
    "length", "count", "reverse", "crossfade", "repeat", "silence", "tempoSync", "mix"
};

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  return {
      {"Pure Reverse Delay",    {{"length", 50}, {"count", 1}, {"reverse", 100}, {"crossfade", 10}, {"repeat",  0}, {"silence",  0}, {"tempoSync", 0}, {"mix", 100}}},
      {"Tight Reverse (250ms)", {{"length", 25}, {"count", 1}, {"reverse", 100}, {"crossfade", 15}, {"repeat",  0}, {"silence",  0}, {"tempoSync", 0}, {"mix", 100}}},
      {"rIDMa Dizzyficator",    {{"length", 25}, {"count", 4}, {"reverse",  50}, {"crossfade", 10}, {"repeat", 25}, {"silence", 10}, {"tempoSync", 0}, {"mix", 100}}},
      {"Glitch Chopper",        {{"length", 12}, {"count", 8}, {"reverse",  35}, {"crossfade",  5}, {"repeat", 40}, {"silence", 30}, {"tempoSync", 0}, {"mix", 100}}},
      {"Synced 2-Tick Reverse", {{"length", 32}, {"count", 1}, {"reverse", 100}, {"crossfade", 12}, {"repeat",  0}, {"silence",  0}, {"tempoSync", 1}, {"mix", 100}}},
  };
}

int Plugin::nextRand100() {
  uint32_t x = rngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rngState = x;
  return (int)(x % 100u);
}

int Plugin::nextRandInt(int n) {
  if (n <= 1) return 0;
  uint32_t x = rngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rngState = x;
  return (int)(x % (uint32_t)n);
}

int Plugin::computePartSamples(double bpm) const {
  int cnt = std::clamp(params.count, 1, 16);
  int maxPerPart = kMaxCycleSamples / cnt;
  int samps;
  if (params.tempoSync) {
    // Tempo-synced: Length in 1/16th ticks (16 = 1 tick = 16th note, 32 = 2 ticks = 8th note, 64 = 1 beat)
    double safeBpm = std::clamp(bpm, 20.0, 400.0);
    double samplesPerTick = sampleRate * 60.0 / (safeBpm * 4.0);
    samps = (int)std::lround(samplesPerTick * (params.length / 16.0));
  } else {
    // Free mode: 10 ms per step (1..100 => 10 ms .. 1000 ms, default 50 => 500 ms)
    samps = (int)std::lround(sampleRate * (params.length * 0.01));
  }
  return std::clamp(samps, 64, maxPerPart);
}

void Plugin::pickNextPart() {
  fadeFromL = lastOutL;
  fadeFromR = lastOutR;

  if (playCount <= 1) {
    curPart = 0;
  } else if (hasPlayedOnce && params.repeat > 0 && nextRand100() < params.repeat) {
    curPart = std::clamp(curPart, 0, playCount - 1);
  } else {
    curPart = nextRandInt(playCount);
  }

  curSilent = (params.silence > 0 && nextRand100() < params.silence);
  curReverse = (params.reverse >= 100) || (params.reverse > 0 && nextRand100() < params.reverse);
  hasPlayedOnce = true;
}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  return {
      {"length", params.length}, {"count", params.count}, {"reverse", params.reverse},
      {"crossfade", params.crossfade}, {"repeat", params.repeat}, {"silence", params.silence},
      {"tempoSync", params.tempoSync}, {"mix", params.mix}
  };
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) hostParams->rescan(host, flags);
}

void Plugin::applyPreset(int oneBasedIdx) {
  const auto *pr = bank.at(oneBasedIdx);
  if (!pr) { currentPreset = 0; return; }
  currentPreset = oneBasedIdx;
  params.length    = std::clamp(pr->get("length", 50), 1, 100);
  params.count     = std::clamp(pr->get("count", 1), 1, 16);
  params.reverse   = std::clamp(pr->get("reverse", 100), 0, 100);
  params.crossfade = std::clamp(pr->get("crossfade", 10), 0, 100);
  params.repeat    = std::clamp(pr->get("repeat", 0), 0, 100);
  params.silence   = std::clamp(pr->get("silence", 0), 0, 100);
  params.tempoSync = std::clamp(pr->get("tempoSync", 0), 0, 1);
  params.mix       = std::clamp(pr->get("mix", 100), 0, 100);
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("rIDMa") {
  for (int b = 0; b < 2; ++b) {
    bufL[b].assign(kMaxCycleSamples, 0.0f);
    bufR[b].assign(kMaxCycleSamples, 0.0f);
  }
  bank.load(getFactoryPresets(), kRidmaKeys);
  if (bank.count() > 0) applyPreset(1);
}

Plugin::~Plugin() {}

bool Plugin::init() {
  if (host) hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  return true;
}

void Plugin::activate(double sr, uint32_t, uint32_t) {
  sampleRate = std::max(8000.0, sr);
  for (int b = 0; b < 2; ++b) {
    std::fill(bufL[b].begin(), bufL[b].end(), 0.0f);
    std::fill(bufR[b].begin(), bufR[b].end(), 0.0f);
  }
  writeBank = 0;
  writePos = 0;
  writeCount = std::clamp(params.count, 1, 16);
  writePartLen = computePartSamples(120.0);
  playCount = writeCount;
  playPartLen = writePartLen;
  playPartPos = 0;
  curPart = 0;
  curReverse = (params.reverse > 0);
  curSilent = false;
  hasPlayedOnce = false;
  lastOutL = lastOutR = 0.0f;
  fadeFromL = fadeFromR = 0.0f;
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
  case kParamLength:    params.length = std::clamp(val, 1, 100); break;
  case kParamCount:     params.count = std::clamp(val, 1, 16); break;
  case kParamReverse:   params.reverse = std::clamp(val, 0, 100); break;
  case kParamCrossfade: params.crossfade = std::clamp(val, 0, 100); break;
  case kParamRepeat:    params.repeat = std::clamp(val, 0, 100); break;
  case kParamSilence:   params.silence = std::clamp(val, 0, 100); break;
  case kParamTempoSync: params.tempoSync = std::clamp(val, 0, 1); break;
  case kParamMix:       params.mix = std::clamp(val, 0, 100); break;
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
  case kParamLength:        *value = params.length; return true;
  case kParamCount:         *value = params.count; return true;
  case kParamReverse:       *value = params.reverse; return true;
  case kParamCrossfade:     *value = params.crossfade; return true;
  case kParamRepeat:        *value = params.repeat; return true;
  case kParamSilence:       *value = params.silence; return true;
  case kParamTempoSync:     *value = params.tempoSync; return true;
  case kParamMix:           *value = params.mix; return true;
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

  for (uint32_t i = 0; i < frames; ++i) {
    while (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time > i) break;
      if (hdr->type == CLAP_EVENT_PARAM_VALUE) handleParamValue((const clap_event_param_value_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI) handleMidi((const clap_event_midi_t *)hdr);
      ev_index++;
    }

    // 1. Record incoming audio into writeBank
    int writeTotal = writePartLen * writeCount;
    if (writePos < kMaxCycleSamples) {
      bufL[writeBank][writePos] = inL[i];
      bufR[writeBank][writePos] = inR[i];
    }
    writePos++;

    // 2. Read from playBank (the opposite bank)
    int playBank = 1 - writeBank;
    float wetL = 0.0f;
    float wetR = 0.0f;

    if (!curSilent && playPartLen > 0) {
      int partBase = curPart * playPartLen;
      int offset = curReverse ? (playPartLen - 1 - playPartPos) : playPartPos;
      int readIdx = std::clamp(partBase + offset, 0, kMaxCycleSamples - 1);
      wetL = bufL[playBank][readIdx];
      wetR = bufR[playBank][readIdx];
    }

    // Smooth boundary crossfade (Crossfade 0..100% -> 0..50% of part length, minimum ~1ms if Crossfade > 0)
    int xfadeLen = 0;
    if (params.crossfade > 0) {
      xfadeLen = std::max(16, (int)(playPartLen * (params.crossfade / 200.0)));
      xfadeLen = std::min(xfadeLen, playPartLen / 2);
    }
    if (xfadeLen > 0 && playPartPos < xfadeLen) {
      float t = (float)playPartPos / (float)xfadeLen;
      wetL = fadeFromL * (1.0f - t) + wetL * t;
      wetR = fadeFromR * (1.0f - t) + wetR * t;
    }

    lastOutL = wetL;
    lastOutR = wetR;

    float wetMix = params.mix * 0.01f;
    float dryMix = 1.0f - wetMix;
    outL[i] = inL[i] * dryMix + wetL * wetMix;
    outR[i] = inR[i] * dryMix + wetR * wetMix;

    // 3. Advance playback part counter
    playPartPos++;
    if (playPartPos >= playPartLen) {
      playPartPos = 0;
      pickNextPart();
    }

    // 4. Swap banks when full cycle of writeCount parts has been captured
    if (writePos >= writeTotal) {
      writePos = 0;
      playPartLen = writePartLen;
      playCount = writeCount;
      writeBank = 1 - writeBank;
      // Pick up any updated Length / Count / Tempo for the next capture cycle
      writeCount = std::clamp(params.count, 1, 16);
      writePartLen = computePartSamples(bpm);
      playPartPos = 0;
      pickNextPart();
    }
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

static uint32_t params_count(const struct clap_plugin *) { return kParamTotal; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;
  strncpy(info->module, index >= kParamPreset ? "Presets" : "rIDMa", CLAP_NAME_SIZE);

  switch (index) {
  case kParamLength:        strncpy(info->name, "Length", CLAP_NAME_SIZE); info->min_value = 1; info->max_value = 100; info->default_value = 50; return true;
  case kParamCount:         strncpy(info->name, "Count", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 1; info->max_value = 16; info->default_value = 1; return true;
  case kParamReverse:       strncpy(info->name, "Reverse", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 100; info->default_value = 100; return true;
  case kParamCrossfade:     strncpy(info->name, "Crossfade", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 100; info->default_value = 10; return true;
  case kParamRepeat:        strncpy(info->name, "Repeat", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 100; info->default_value = 0; return true;
  case kParamSilence:       strncpy(info->name, "Silence", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 100; info->default_value = 0; return true;
  case kParamTempoSync:     strncpy(info->name, "Tempo Sync", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamMix:           strncpy(info->name, "Wet/Dry Mix", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 100; info->default_value = 100; return true;
  case kParamPreset:        strncpy(info->name, "Preset Bank", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = (double)BuzzRevival::PresetBank::kMaxPresets; info->default_value = p->presetBank().count() > 0 ? 1.0 : 0.0; return true;
  case kParamSaveOverwrite: strncpy(info->name, "Save Overwrite", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamSaveNew:       strncpy(info->name, "Save As New", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
  case kParamReloadBank:    strncpy(info->name, "Reload Bank", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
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
  case kParamLength:
    snprintf(display, size, "%d (%d ms / %.2f t)", iv, iv * 10, iv / 16.0);
    return true;
  case kParamCount:
    snprintf(display, size, "%d parts", std::clamp(iv, 1, 16));
    return true;
  case kParamReverse:
  case kParamCrossfade:
  case kParamRepeat:
  case kParamSilence:
  case kParamMix:
    snprintf(display, size, "%d %%", std::clamp(iv, 0, 100));
    return true;
  case kParamTempoSync:
    snprintf(display, size, "%s", iv ? "Sync (Ticks/16)" : "Free (10ms)");
    return true;
  case kParamPreset: {
    const auto *pr = p->presetBank().at(iv);
    if (!pr) snprintf(display, size, "Manual");
    else snprintf(display, size, "%02d: %s", iv, pr->name.c_str());
    return true;
  }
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
    .id = "org.buzzmachines.ridma",
    .name = "rIDMa",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "1.0.0",
    .description = "Clean-sheet CLAP reimplementation of LarsHaKa rIDMa reverse delay & randomizing buffer dizzyficator",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_DELAY, CLAP_PLUGIN_FEATURE_GLITCH, CLAP_PLUGIN_FEATURE_STEREO, nullptr}};

} // namespace rIDMa

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *, const clap_host_t *host, const char *plugin_id) {
  if (strcmp(plugin_id, rIDMa::Plugin::descriptor.id) != 0) return nullptr;
  auto *p = new rIDMa::Plugin(host);
  auto *cp = new clap_plugin_t;
  cp->desc = &rIDMa::Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) { return ((rIDMa::Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (rIDMa::Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) {
    ((rIDMa::Plugin *)p->plugin_data)->activate(sr, min, max); return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((rIDMa::Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *) { return true; };
  cp->stop_processing = [](const clap_plugin_t *) {};
  cp->reset = [](const clap_plugin_t *) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *pt) { return ((rIDMa::Plugin *)p->plugin_data)->process(pt); };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) { return ((rIDMa::Plugin *)p->plugin_data)->getExtension(id); };
  cp->on_main_thread = [](const clap_plugin_t *) {};
  return cp;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &rIDMa::Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  return strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : nullptr;
}
extern "C" bool clap_init(const char *) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clap_init, clap_deinit, get_factory};
