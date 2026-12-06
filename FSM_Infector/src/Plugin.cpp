#include "Plugin.h"
#include "Tables.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Infector;

enum ParamIds {
  kParamWaveA = 0,
  kParamPWMRateA,
  kParamPWMRangeA,
  kParamPWOffsetA,
  kParamWaveB,
  kParamPWMRateB,
  kParamPWMRangeB,
  kParamPWOffsetB,
  kParamTranspose,
  kParamDetune,
  kParamOscMix,
  kParamSubOscWave,
  kParamSubOscVol,
  kParamGlide,
  kParamFilterType,
  kParamCutoff,
  kParamResonance,
  kParamModulation,
  kParamFilterAttack,
  kParamFilterDecay,
  kParamFilterSustain,
  kParamFilterRelease,
  kParamFilterShape,
  kParamFilterInertia,
  kParamFilterKeyTrack,
  kParamLFORate,
  kParamLFOAmount1,
  kParamLFOAmount2,
  kParamLFOShape,
  kParamLFO2Rate,
  kParamLFO2Amount1,
  kParamLFO2Amount2,
  kParamLFO2Shape,
  kParamAmpAttack,
  kParamAmpDecay,
  kParamAmpSustain,
  kParamAmpRelease,
  kParamLFOMode,
  kParamBuzzMode,
  kParamMaxVoices,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamCount
};

struct ParamSpec {
  const char *name;
  const char *jsonKey;
  int minVal;
  int maxVal;
  int defVal;
  int InfectParams::*member;
};

static const ParamSpec kSpecs[38] = {
    {"OSC1 Wave",       "waveA",     0,  22,   3, &InfectParams::waveformA},
    {"OSC1 PWM Rate",   "pwmRateA",  0, 239,  80, &InfectParams::pwmRateA},
    {"OSC1 PWM Depth",  "pwmRangeA", 0, 239, 100, &InfectParams::pwmRangeA},
    {"OSC1 PW Offset",  "pwOffA",    0, 240, 180, &InfectParams::pwOffsetA},
    {"OSC2 Wave",       "waveB",     0,  22,   3, &InfectParams::waveformB},
    {"OSC2 PWM Rate",   "pwmRateB",  0, 239,  80, &InfectParams::pwmRateB},
    {"OSC2 PWM Depth",  "pwmRangeB", 0, 239, 180, &InfectParams::pwmRangeB},
    {"OSC2 PW Offset",  "pwOffB",    0, 240, 120, &InfectParams::pwOffsetB},
    {"OSC2 Transpose",  "transpose", 0,  72,  48, &InfectParams::transpose},
    {"OSC2 Detune",     "detune",    0, 240,   8, &InfectParams::detune},
    {"OSC Mix",         "oscMix",    0, 240,  60, &InfectParams::oscMix},
    {"SubOsc Wave",     "subWave",   0,  20,   1, &InfectParams::subOscWave},
    {"SubOsc Vol",      "subVol",    0, 240, 240, &InfectParams::subOscVol},
    {"Glide",           "glide",     0, 240,   0, &InfectParams::glide},
    {"Filter Type",     "filtType",  0,  17,   1, &InfectParams::filterType},
    {"Filter Cutoff",   "cutoff",    0, 240,  60, &InfectParams::filterCutoff},
    {"Filter Reso",     "res",       0, 240,   0, &InfectParams::filterResonance},
    {"Filter EnvMod",   "filtMod",   0, 240, 200, &InfectParams::filterModulation},
    {"Filter Attack",   "filtAtk",   0, 240,  50, &InfectParams::filterAttack},
    {"Filter Decay",    "filtDec",   0, 240,  80, &InfectParams::filterDecay},
    {"Filter Sustain",  "filtSus",   0, 240,  40, &InfectParams::filterSustain},
    {"Filter Release",  "filtRel",   0, 240,  10, &InfectParams::filterRelease},
    {"Filter Shape",    "filtShape", 0, 240, 100, &InfectParams::filterShape},
    {"Filter Inertia",  "filtInr",   0, 240,  90, &InfectParams::filterInertia},
    {"Filter KTrack",   "filtKTrk",  0, 240, 180, &InfectParams::filterKeyTrack},
    {"LFO1 Rate",       "lfo1Rate",  0, 254,  80, &InfectParams::lfo1Rate},
    {"LFO1 -> Cutoff",  "lfo1Cut",   0, 240, 140, &InfectParams::lfo1Amount1},
    {"LFO1 -> Env",     "lfo1Env",   0, 240, 120, &InfectParams::lfo1Amount2},
    {"LFO1 Shape",      "lfo1Shape", 0,  16,   0, &InfectParams::lfo1Shape},
    {"LFO2 Rate",       "lfo2Rate",  0, 254,  80, &InfectParams::lfo2Rate},
    {"LFO2 -> Cutoff",  "lfo2Cut",   0, 240, 120, &InfectParams::lfo2Amount1},
    {"LFO2 -> Res",     "lfo2Res",   0, 240, 120, &InfectParams::lfo2Amount2},
    {"LFO2 Shape",      "lfo2Shape", 0,  16,   0, &InfectParams::lfo2Shape},
    {"Amp Attack",      "ampAtk",    0, 240,  40, &InfectParams::ampAttack},
    {"Amp Decay",       "ampDec",    0, 240,  40, &InfectParams::ampDecay},
    {"Amp Sustain",     "ampSus",    0, 240, 180, &InfectParams::ampSustain},
    {"Amp Release",     "ampRel",    0, 240,  20, &InfectParams::ampRelease},
    {"Mode Flags",      "modeFlags", 0, 127,   0, &InfectParams::lfoMode},
};

static std::vector<std::string> getKeys() {
  std::vector<std::string> keys;
  keys.reserve(38);
  for (const auto &s : kSpecs) keys.emplace_back(s.jsonKey);
  return keys;
}

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  auto makeDef = [](const char *name, int waveA, int waveB, int ftype, int cut, int res, int mod, int aAtk, int aDec, int aSus, int aRel) {
    BuzzRevival::Preset pr;
    pr.name = name;
    for (const auto &s : kSpecs) pr.values.emplace_back(s.jsonKey, s.defVal);
    auto set = [&](const char *k, int v) {
      for (auto &kv : pr.values) if (kv.first == k) kv.second = v;
    };
    set("waveA", waveA); set("waveB", waveB); set("filtType", ftype);
    set("cutoff", cut); set("res", res); set("filtMod", mod);
    set("ampAtk", aAtk); set("ampDec", aDec); set("ampSus", aSus); set("ampRel", aRel);
    return pr;
  };
  return {
      makeDef("Infector Default", 3, 3, 1,  80,  40, 200,  5, 40, 180, 20),
      makeDef("Techno Stab",      1, 3, 2,  55, 160, 220,  0, 50,  60, 15),
      makeDef("Acid Lead",        1, 1, 5,  70, 190, 210,  0, 45, 120, 10),
      makeDef("Dark Bass",        1, 2, 0,  45,  80, 175,  0, 60, 160, 15),
      makeDef("Vocal Pad",        3, 6, 15, 110, 140, 160, 80, 90, 200, 90),
  };
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("Infector") {
  for (int i = 0; i < MAX_VOICES; ++i) activeNotes[i] = -1;
  bank.load(getFactoryPresets(), getKeys());
  if (bank.count() > 0) applyPreset(1);
}

Plugin::~Plugin() {}

bool Plugin::init() {
  GenerateWaves();
  if (host) {
    hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  }
  return true;
}

void Plugin::activate(double sr, uint32_t minFrames, uint32_t maxFrames) {
  sampleRate = sr;
  for (int i = 0; i < MAX_VOICES; ++i) {
    voices[i].Init((float)sr);
    activeNotes[i] = -1;
  }
}

void Plugin::deactivate() {}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  std::vector<std::pair<std::string, int>> vals;
  vals.reserve(38);
  for (const auto &s : kSpecs) {
    vals.emplace_back(s.jsonKey, params.*(s.member));
  }
  return vals;
}

void Plugin::applyPreset(int oneBasedIdx) {
  const auto *pr = bank.at(oneBasedIdx);
  if (!pr) {
    currentPreset = 0;
    return;
  }
  currentPreset = oneBasedIdx;
  for (const auto &s : kSpecs) {
    params.*(s.member) = std::clamp(pr->get(s.jsonKey, s.defVal), s.minVal, s.maxVal);
  }
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) {
    hostParams->rescan(host, flags);
  }
}

int Plugin::findVoice(int note) {
  int limit = std::clamp(params.maxVoices, 1, MAX_VOICES);
  for (int i = 0; i < limit; ++i) {
    if (activeNotes[i] == note && voices[i].IsActive())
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
  return 0; // Mono / voice steal
}

void Plugin::handleNoteOn(const clap_event_note_t *event) {
  if (event->velocity <= 0.0) {
    handleNoteOff(event);
    return;
  }
  int v = allocVoice();
  activeNotes[v] = event->key;
  voices[v].Trigger(event->key, (float)event->velocity, params);
}

void Plugin::handleNoteOff(const clap_event_note_t *event) {
  if (params.buzzMode)
    return;
  int v = findVoice(event->key);
  if (v != -1) {
    voices[v].Release();
    activeNotes[v] = -1;
  }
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
  if (event->param_id < 38) {
    const auto &s = kSpecs[event->param_id];
    params.*(s.member) = std::clamp(val, s.minVal, s.maxVal);
    return;
  }
  switch (event->param_id) {
  case kParamBuzzMode:
    params.buzzMode = std::clamp(val, 0, 1);
    break;
  case kParamMaxVoices:
    params.maxVoices = std::clamp(val, 1, MAX_VOICES);
    for (int i = params.maxVoices; i < MAX_VOICES; ++i) {
      voices[i].Reset();
      activeNotes[i] = -1;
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
  if (param_id < 38) {
    *value = (double)(params.*(kSpecs[param_id].member));
    return true;
  }
  switch (param_id) {
  case kParamBuzzMode:      *value = (double)params.buzzMode; return true;
  case kParamMaxVoices:     *value = (double)params.maxVoices; return true;
  case kParamPreset:        *value = (double)currentPreset; return true;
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
  uint32_t current_frame = 0;

  float *outL = process->audio_outputs[0].data32[0];
  float *outR = process->audio_outputs[0].data32[1];
  std::memset(outL, 0, frames * sizeof(float));
  std::memset(outR, 0, frames * sizeof(float));

  // Advance global LFOs & PWM LFOs (block rate)
  float dt = (float)frames / (float)sampleRate;
  auto rateToHz = [](int r) -> float { return 0.1f * std::pow(200.0f, std::clamp(r, 0, 254) / 254.0f); };
  lfo1Phase = std::fmod(lfo1Phase + 2.0f * (float)PI * rateToHz(params.lfo1Rate) * dt, 2.0f * (float)PI);
  lfo2Phase = std::fmod(lfo2Phase + 2.0f * (float)PI * rateToHz(params.lfo2Rate) * dt, 2.0f * (float)PI);
  pwm1Phase = std::fmod(pwm1Phase + 2.0f * (float)PI * rateToHz(params.pwmRateA) * dt, 2.0f * (float)PI);
  pwm2Phase = std::fmod(pwm2Phase + 2.0f * (float)PI * rateToHz(params.pwmRateB) * dt, 2.0f * (float)PI);

  float lfo1Val = CalcLFO(std::clamp(params.lfo1Shape, 0, 16), lfo1Phase);
  float lfo2Val = CalcLFO(std::clamp(params.lfo2Shape, 0, 16), lfo2Phase);
  float pwm1Val = std::sin(pwm1Phase);
  float pwm2Val = std::sin(pwm2Phase);

  while (current_frame < frames) {
    uint32_t block_end = frames;
    if (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time < frames && hdr->time > current_frame) block_end = hdr->time;
      else if (hdr->time <= current_frame) block_end = current_frame;
    }

    uint32_t count = block_end - current_frame;
    if (count > 0) {
      for (int i = 0; i < MAX_VOICES; ++i) {
        if (voices[i].IsActive()) {
          voices[i].Process(outL + current_frame, outR + current_frame, (int)count,
                            params, lfo1Val, lfo2Val, pwm1Val, pwm2Val);
        }
      }
      current_frame += count;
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

bool Plugin::stateSave(const clap_ostream_t *stream) {
  uint32_t ver = 2;
  if (stream->write(stream, &ver, sizeof(ver)) != sizeof(ver)) return false;
  return stream->write(stream, &params, sizeof(InfectParams)) == sizeof(InfectParams);
}

bool Plugin::stateLoad(const clap_istream_t *stream) {
  uint32_t ver = 0;
  if (stream->read(stream, &ver, sizeof(ver)) != sizeof(ver)) return false;
  if (ver != 2) return false;
  if (stream->read(stream, &params, sizeof(InfectParams)) != sizeof(InfectParams)) return false;
  currentPreset = 0;
  return true;
}

static uint32_t params_count(const struct clap_plugin *) { return kParamCount; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;

  if (index < 38) {
    const auto &s = kSpecs[index];
    strncpy(info->name, s.name, CLAP_NAME_SIZE);
    strncpy(info->module, (index < 14 ? "Oscillators" : (index < 25 ? "Filter" : (index < 33 ? "LFO" : "Amp"))), CLAP_NAME_SIZE);
    info->min_value = s.minVal;
    info->max_value = s.maxVal;
    info->default_value = s.defVal;
    if (index == kParamWaveA || index == kParamWaveB || index == kParamSubOscWave ||
        index == kParamFilterType || index == kParamLFOShape || index == kParamLFO2Shape) {
      info->flags |= CLAP_PARAM_IS_STEPPED;
    }
    return true;
  }

  strncpy(info->module, "Presets", CLAP_NAME_SIZE);
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
  switch (index) {
  case kParamBuzzMode:
    strncpy(info->module, "Main", CLAP_NAME_SIZE);
    strncpy(info->name, "Buzz Mode (Hold)", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 1; info->default_value = 1;
    return true;
  case kParamMaxVoices:
    strncpy(info->module, "Main", CLAP_NAME_SIZE);
    strncpy(info->name, "Dynamic Voices", CLAP_NAME_SIZE);
    info->min_value = 1; info->max_value = 8; info->default_value = 1;
    return true;
  case kParamPreset:
    strncpy(info->name, "Preset Bank", CLAP_NAME_SIZE);
    info->min_value = 0;
    info->max_value = (double)BuzzRevival::PresetBank::kMaxPresets;
    info->default_value = p->presetBank().count() > 0 ? 1.0 : 0.0;
    return true;
  case kParamSaveOverwrite:
    strncpy(info->name, "Save Overwrite", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 1; info->default_value = 0;
    return true;
  case kParamSaveNew:
    strncpy(info->name, "Save As New", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 1; info->default_value = 0;
    return true;
  case kParamReloadBank:
    strncpy(info->name, "Reload Bank", CLAP_NAME_SIZE);
    info->min_value = 0; info->max_value = 1; info->default_value = 0;
    return true;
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
  if (param_id == kParamFilterType) {
    char buf[64] = {};
    C6thOrderFilter::GetFilterDesc(buf, std::clamp(iv, 0, 17));
    snprintf(display, size, "%s", buf);
    return true;
  }
  if (param_id == kParamBuzzMode) {
    snprintf(display, size, "%s", iv ? "Buzz (No NoteOff)" : "MIDI");
    return true;
  }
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
    .id = "org.buzzmachines.infector",
    .name = "Infector",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "2.0.0",
    .description = "FSM Infector CLAP Port (Bandlimited 2-Osc + Sub, 18 6th-order filters, 2 LFOs, Preset Bank)",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, nullptr}};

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

static const clap_plugin_factory_t plugin_factory = {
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
