#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace PhatMan {

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kTwoPi = 2.0 * kPi;

bool Plugin::tablesInited = false;
std::vector<float> Plugin::funcTable;

enum ParamIds {
  kParamDryOut = 0,
  kParamMinDelay,
  kParamModDepth,
  kParamLfoRate,
  kParamWetOut,
  kParamFeedback,
  kParamPhasing,
  kParamLfoShape,
  kParamResetPhase,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamCount
};

static const std::vector<std::string> kPhatKeys = {
    "dryOut", "minDelay", "modDepth", "lfoRate", "wetOut", "feedback", "phasing", "lfoShape"
};

static const char *kShapeNames[8] = {
    "Sine", "Triangle", "Saw Up", "Saw Down", "Phat", "Weirdo 1", "Weirdo 2", "Weirdo 3"
};

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  return {
      {"Phat Flanger",     {{"dryOut", 240}, {"minDelay", 15}, {"modDepth", 35}, {"lfoRate",  32}, {"wetOut", 240}, {"feedback", 104}, {"phasing", 32}, {"lfoShape", 4}}},
      {"Jet Plane Sweep",  {{"dryOut", 240}, {"minDelay",  5}, {"modDepth", 60}, {"lfoRate",  18}, {"wetOut", 240}, {"feedback", 120}, {"phasing", 48}, {"lfoShape", 4}}},
      {"Hollow Negative",  {{"dryOut", 240}, {"minDelay", 12}, {"modDepth", 28}, {"lfoRate",  25}, {"wetOut", 240}, {"feedback",  12}, {"phasing", 32}, {"lfoShape", 4}}},
      {"Weirdo Chorus",    {{"dryOut", 240}, {"minDelay", 45}, {"modDepth", 30}, {"lfoRate",  42}, {"wetOut", 220}, {"feedback",  82}, {"phasing", 16}, {"lfoShape", 5}}},
      {"Metallic Comb",    {{"dryOut", 200}, {"minDelay",  8}, {"modDepth", 12}, {"lfoRate",  85}, {"wetOut", 240}, {"feedback", 122}, {"phasing", 64}, {"lfoShape", 7}}},
  };
}

void Plugin::initTables() {
  if (tablesInited) return;
  funcTable.assign(7 * kTableSize, 0.0f);

  // Exact Krzysztof Foltman FSM PhatMan wavetables!
  const double slope = 12.0;
  double accum = 0.0;
  uint32_t rng = 0x13579BDFu;
  auto nextByte = [&]() -> int {
    rng = rng * 1664525u + 1013904223u;
    return (int)((rng >> 16) & 255);
  };

  for (int i = 0; i < kTableSize; ++i) {
    accum = accum * 0.8 + 0.2 * (nextByte() / 256.0) *
                              (i < kTableSize / 2 ? 1.0 : (1.0 - (i - kTableSize / 2) / (kTableSize / 2.0)));
    // Shape 1 (index 0): Triangle
    funcTable[i + 0 * kTableSize] = (float)((i < kTableSize / 2) ? (i * 4.0 / kTableSize - 1.0) : (3.0 - i * 4.0 / kTableSize));
    // Shape 2 (index 1): Saw Up (cosine-smoothed edge)
    double saw = (i < kTableSize / slope)
                     ? -std::cos(i * kPi / (kTableSize / slope))
                     : (-1.0 + 2.0 * ((kTableSize - i) / (kTableSize - kTableSize / slope)));
    funcTable[i + 1 * kTableSize] = (float)saw;
    // Shape 3 (index 2): Saw Down
    funcTable[i + 2 * kTableSize] = (float)(-saw);
    // Shape 5 (index 4): Weirdo 1
    funcTable[i + 4 * kTableSize] = (float)std::sin(i * kTwoPi / 8192.0 + 0.8 * std::cos(i * 6.0 * kPi / 8192.0) + 0.7 * std::sin(i * 10.0 * kPi / 8192.0));
    // Shape 6 (index 5): Weirdo 2
    funcTable[i + 5 * kTableSize] = (float)std::sin(kPi * std::cos(i * kTwoPi / 8192.0) + 0.1 * accum);
    // Shape 7 (index 6): Weirdo 3
    funcTable[i + 6 * kTableSize] = (float)std::sin(i * kTwoPi / 8192.0 + 0.3 * std::cos(i * 10.0 * kPi / 8192.0) + 0.4 * std::cos(i * 12.0 * kPi / 8192.0));
  }

  // Shape 4 (index 3): PHAT (bi-parabolic arch!)
  for (int i = 0; i < kTableSize / 2; ++i) {
    double phs = double(i - kTableSize / 4) / (kTableSize / 4);
    funcTable[i + 3 * kTableSize] = (float)(phs * phs - 1.0);
    funcTable[i + 3 * kTableSize + kTableSize / 2] = (float)(-(phs * phs - 1.0));
  }

  tablesInited = true;
}

float Plugin::evalLfo(int shape, double phaseRad) const {
  double p = std::fmod(phaseRad, kTwoPi);
  if (p < 0.0) p += kTwoPi;
  if (shape <= 0) {
    return (float)std::sin(p);
  }
  int tblIdx = std::clamp(shape - 1, 0, 6);
  double fpos = (p / kTwoPi) * kTableSize;
  int i0 = ((int)fpos) & (kTableSize - 1);
  int i1 = (i0 + 1) & (kTableSize - 1);
  float frac = (float)(fpos - std::floor(fpos));
  int base = tblIdx * kTableSize;
  return funcTable[base + i0] + (funcTable[base + i1] - funcTable[base + i0]) * frac;
}

double Plugin::lfoRateToDeltaPhase(int rate, double bpm) const {
  // FSM PhatMan LFO rate: 0..239 free Hz (0.033 .. ~39 Hz), 240..254 tempo-synced
  if (rate < 240) {
    double hz = 0.033 * std::pow(1.03, (double)std::clamp(rate, 0, 239));
    return kTwoPi * hz / sampleRate;
  }
  // Tempo-synced divisions (in beats per cycle)
  static const double kSyncBeats[15] = {
      32.0, 24.0, 16.0, 12.0, 8.0, 6.0, 4.0, 3.0, 2.0, 1.5, 1.0, 0.75, 0.5, 0.375, 0.25
  };
  int idx = std::clamp(rate - 240, 0, 14);
  double beatsPerSec = std::max(20.0, bpm) / 60.0;
  double hz = beatsPerSec / kSyncBeats[idx];
  return kTwoPi * hz / sampleRate;
}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  return {
      {"dryOut", params.dryOut}, {"minDelay", params.minDelay}, {"modDepth", params.modDepth},
      {"lfoRate", params.lfoRate}, {"wetOut", params.wetOut}, {"feedback", params.feedback},
      {"phasing", params.stereoPhasing}, {"lfoShape", params.lfoShape}
  };
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) hostParams->rescan(host, flags);
}

void Plugin::applyPreset(int oneBasedIdx) {
  const auto *pr = bank.at(oneBasedIdx);
  if (!pr) { currentPreset = 0; return; }
  currentPreset = oneBasedIdx;
  params.dryOut = std::clamp(pr->get("dryOut", 240), 0, 240);
  params.minDelay = std::clamp(pr->get("minDelay", 20), 1, 100);
  params.modDepth = std::clamp(pr->get("modDepth", 10), 1, 100);
  params.lfoRate = std::clamp(pr->get("lfoRate", 10), 0, 254);
  params.wetOut = std::clamp(pr->get("wetOut", 240), 0, 240);
  params.feedback = std::clamp(pr->get("feedback", 64), 0, 128);
  params.stereoPhasing = std::clamp(pr->get("phasing", 32), 0, 128);
  params.lfoShape = std::clamp(pr->get("lfoShape", 4), 0, 7);
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("PhatMan") {
  initTables();
  buffer.assign(kMaxDelay, 0.0f);
  bank.load(getFactoryPresets(), kPhatKeys);
  if (bank.count() > 0) applyPreset(1);
}

Plugin::~Plugin() {}

bool Plugin::init() {
  if (host) hostParams = (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
  return true;
}

void Plugin::activate(double sr, uint32_t, uint32_t) {
  sampleRate = std::max(8000.0, sr);
  std::fill(buffer.begin(), buffer.end(), 0.0f);
  writePos = 0;
  lfoPhase = 0.0;
  lastPosL = lastPosR = 0.0f;
  acPosL = acPosR = 0.0f;
  posDirty = false;
  hasLastPos = false;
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
  case kParamDryOut:    params.dryOut = std::clamp(val, 0, 240); break;
  case kParamMinDelay:  params.minDelay = std::clamp(val, 1, 100); posDirty = true; break;
  case kParamModDepth:  params.modDepth = std::clamp(val, 1, 100); posDirty = true; break;
  case kParamLfoRate:   params.lfoRate = std::clamp(val, 0, 254); break;
  case kParamWetOut:    params.wetOut = std::clamp(val, 0, 240); break;
  case kParamFeedback:  params.feedback = std::clamp(val, 0, 128); break;
  case kParamPhasing:   params.stereoPhasing = std::clamp(val, 0, 128); posDirty = true; break;
  case kParamLfoShape:  params.lfoShape = std::clamp(val, 0, 7); posDirty = true; break;
  case kParamResetPhase:
    if (val >= 1) {
      lfoPhase = 0.0;
      posDirty = true;
      rescanHost(CLAP_PARAM_RESCAN_VALUES);
    }
    break;
  case kParamPreset:
    if (val != currentPreset) {
      applyPreset(val);
      posDirty = true;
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
  case kParamDryOut:        *value = params.dryOut; return true;
  case kParamMinDelay:      *value = params.minDelay; return true;
  case kParamModDepth:      *value = params.modDepth; return true;
  case kParamLfoRate:       *value = params.lfoRate; return true;
  case kParamWetOut:        *value = params.wetOut; return true;
  case kParamFeedback:      *value = params.feedback; return true;
  case kParamPhasing:       *value = params.stereoPhasing; return true;
  case kParamLfoShape:      *value = params.lfoShape; return true;
  case kParamResetPhase:    *value = 0.0; return true;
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

  // Sample-rate-calibrated anti-click decay (equivalent to 0.9995 at 44.1 kHz)
  const float acDecay = std::pow(0.9995f, (float)(44100.0 / sampleRate));

  for (uint32_t i = 0; i < frames; ++i) {
    while (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time > i) break;
      if (hdr->type == CLAP_EVENT_PARAM_VALUE) handleParamValue((const clap_event_param_value_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI) handleMidi((const clap_event_midi_t *)hdr);
      ev_index++;
    }

    float dryGain = params.dryOut ? (float)std::pow(2.0, (params.dryOut / 10.0 - 24.0) / 6.0) : 0.0f;
    float wetGain = params.wetOut ? (float)std::pow(2.0, (params.wetOut / 10.0 - 24.0) / 6.0) : 0.0f;
    float minDelaySamps = (float)(sampleRate * (params.minDelay / 10000.0));
    float modDepthSamps = (float)(sampleRate * (params.modDepth / 10000.0));
    float fb = (float)((params.feedback - 64) / 64.0) * fbLimiter;
    double stereoShiftRad = ((params.stereoPhasing - 64) / 64.0) * kPi;
    double dPhase = lfoRateToDeltaPhase(params.lfoRate, bpm);

    float pos0 = minDelaySamps + modDepthSamps * 0.5f;
    float dpos = modDepthSamps * 0.5f;

    float targetPosL = pos0 + dpos * evalLfo(params.lfoShape, lfoPhase);
    float targetPosR = pos0 + dpos * evalLfo(params.lfoShape, lfoPhase + stereoShiftRad);

    // Original FSM PhatMan anti-click delay-jump smoothing
    if (posDirty && hasLastPos) {
      acPosL = lastPosL - targetPosL;
      acPosR = lastPosR - targetPosR;
      posDirty = false;
    } else if (posDirty) {
      posDirty = false;
    }
    float posL = targetPosL + acPosL;
    float posR = targetPosR + acPosR;
    acPosL *= acDecay;
    acPosR *= acDecay;
    lastPosL = posL;
    lastPosR = posR;
    hasLastPos = true;

    posL = std::clamp(posL, 1.0f, (float)(kMaxDelay - 4));
    posR = std::clamp(posR, 1.0f, (float)(kMaxDelay - 4));

    auto readDelay = [&](float d) -> float {
      float fpos = (float)writePos - d;
      while (fpos < 0.0f) fpos += (float)kMaxDelay;
      int i0 = ((int)fpos) & kDelayMask;
      int i1 = (i0 + 1) & kDelayMask;
      float frac = fpos - std::floor(fpos);
      return buffer[i0] + (buffer[i1] - buffer[i0]) * frac;
    };

    float delayedL = readDelay(posL);
    float delayedR = readDelay(posR);

    // FSM PhatMan signature mono-summed cross-feedback delay line (0.995 max feedback limiter)
    float fbIn = 0.5f * (inL[i] + inR[i] + (delayedL + delayedR) * fb);
    buffer[writePos] = std::clamp(fbIn, -8.0f, 8.0f);
    writePos = (writePos + 1) & kDelayMask;

    outL[i] = inL[i] * dryGain + delayedL * wetGain;
    outR[i] = inR[i] * dryGain + delayedR * wetGain;

    lfoPhase += dPhase;
    if (lfoPhase >= kTwoPi) lfoPhase -= kTwoPi;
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
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;
  strncpy(info->module, index >= kParamPreset ? "Presets" : "Flanger", CLAP_NAME_SIZE);

  switch (index) {
  case kParamDryOut:        strncpy(info->name, "Dry Out", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 240; return true;
  case kParamMinDelay:      strncpy(info->name, "Minimum Delay", CLAP_NAME_SIZE); info->min_value = 1; info->max_value = 100; info->default_value = 15; return true;
  case kParamModDepth:      strncpy(info->name, "Modulation", CLAP_NAME_SIZE); info->min_value = 1; info->max_value = 100; info->default_value = 35; return true;
  case kParamLfoRate:       strncpy(info->name, "LFO Rate", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 254; info->default_value = 32; return true;
  case kParamWetOut:        strncpy(info->name, "Wet Out", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 240; return true;
  case kParamFeedback:      strncpy(info->name, "Feedback", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 104; return true;
  case kParamPhasing:       strncpy(info->name, "Stereo Phasing", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 128; info->default_value = 32; return true;
  case kParamLfoShape:      strncpy(info->name, "LFO Shape", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 7; info->default_value = 4; return true;
  case kParamResetPhase:    strncpy(info->name, "Reset Phase", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 0; return true;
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
  case kParamDryOut:
  case kParamWetOut:
    if (iv <= 0) snprintf(display, size, "-inf dB");
    else snprintf(display, size, "%.1f dB", iv / 10.0 - 24.0);
    return true;
  case kParamMinDelay:
  case kParamModDepth:
    snprintf(display, size, "%.1f ms", iv / 10.0);
    return true;
  case kParamFeedback:
    snprintf(display, size, "%.1f %%", iv * 100.0 / 64.0 - 100.0);
    return true;
  case kParamPhasing:
    snprintf(display, size, "%.1f deg", (iv - 64) * 180.0 / 64.0);
    return true;
  case kParamLfoRate:
    if (iv < 240) snprintf(display, size, "%.2f Hz", 0.033 * std::pow(1.03, iv));
    else snprintf(display, size, "Sync %d", iv - 239);
    return true;
  case kParamLfoShape:
    snprintf(display, size, "%s", kShapeNames[std::clamp(iv, 0, 7)]);
    return true;
  case kParamPreset: {
    const auto *pr = p->presetBank().at(iv);
    if (!pr) snprintf(display, size, "Manual");
    else snprintf(display, size, "%02d: %s", iv, pr->name.c_str());
    return true;
  }
  case kParamResetPhase:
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
    .id = "org.buzzmachines.phatman",
    .name = "PhatMan",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "1.0.0",
    .description = "FSM PhatMan CLAP Stereo Flanger/Chorus (8 original LFO shapes including Phat & Weirdo 1-3, bipolar feedback, Preset Bank)",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_FLANGER, CLAP_PLUGIN_FEATURE_CHORUS, CLAP_PLUGIN_FEATURE_STEREO, nullptr}};

} // namespace PhatMan

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *, const clap_host_t *host, const char *plugin_id) {
  if (strcmp(plugin_id, PhatMan::Plugin::descriptor.id) != 0) return nullptr;
  auto *p = new PhatMan::Plugin(host);
  auto *cp = new clap_plugin_t;
  cp->desc = &PhatMan::Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) { return ((PhatMan::Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (PhatMan::Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) {
    ((PhatMan::Plugin *)p->plugin_data)->activate(sr, min, max); return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((PhatMan::Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *) { return true; };
  cp->stop_processing = [](const clap_plugin_t *) {};
  cp->reset = [](const clap_plugin_t *) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *pt) { return ((PhatMan::Plugin *)p->plugin_data)->process(pt); };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) { return ((PhatMan::Plugin *)p->plugin_data)->getExtension(id); };
  cp->on_main_thread = [](const clap_plugin_t *) {};
  return cp;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &PhatMan::Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  return strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : nullptr;
}
extern "C" bool clap_init(const char *) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clap_init, clap_deinit, get_factory};
