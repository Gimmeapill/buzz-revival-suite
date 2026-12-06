#include "Plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace PanzerDelay {

static constexpr double kPi = 3.14159265358979323846;

enum ParamIds {
  kParamDryAmp = 0,
  kParamDryLeftPan,
  kParamDryRightPan,
  kParamDelayUnit,
  kParamFilterType,
  kParamCutoff,
  kParamResonance,
  kParamLeftDelayLen,
  kParamRightDelayLen,
  kParamWetAmp,
  kParamWetLeftPan,
  kParamWetRightPan,
  kParamFeedbackAmp,
  kParamPingPong,
  kParamFbSpread,
  kParamPreset,
  kParamSaveOverwrite,
  kParamSaveNew,
  kParamReloadBank,
  kParamCount
};

static const std::vector<std::string> kPanzerKeys = {
    "dryAmp", "dryLeftPan", "dryRightPan", "delayUnit", "filterType", "cutoff", "resonance",
    "leftDelayLen", "rightDelayLen", "wetAmp", "wetLeftPan", "wetRightPan",
    "feedbackAmp", "pingPong", "fbSpread"
};

static const char *kUnitNames[4] = {"Ticks", "Ticks/256", "Samples", "ms"};
static const char *kFilterNames[4] = {"None", "LP", "HP", "BP"};

static std::vector<BuzzRevival::Preset> getFactoryPresets() {
  return {
      {"Dub 3-Tick PingPong", {
          {"dryAmp", 240}, {"dryLeftPan", 0}, {"dryRightPan", 240}, {"delayUnit", 0},
          {"filterType", 1}, {"cutoff", 130}, {"resonance", 140},
          {"leftDelayLen", 3}, {"rightDelayLen", 3}, {"wetAmp", 220},
          {"wetLeftPan", 0}, {"wetRightPan", 240}, {"feedbackAmp", 185},
          {"pingPong", 1}, {"fbSpread", 160}
      }},
      {"Techno 3/4 Poly", {
          {"dryAmp", 240}, {"dryLeftPan", 0}, {"dryRightPan", 240}, {"delayUnit", 0},
          {"filterType", 3}, {"cutoff", 115}, {"resonance", 165},
          {"leftDelayLen", 3}, {"rightDelayLen", 4}, {"wetAmp", 210},
          {"wetLeftPan", 20}, {"wetRightPan", 220}, {"feedbackAmp", 175},
          {"pingPong", 0}, {"fbSpread", 140}
      }},
      {"Clean Stereo 2-Tick", {
          {"dryAmp", 240}, {"dryLeftPan", 0}, {"dryRightPan", 240}, {"delayUnit", 0},
          {"filterType", 0}, {"cutoff", 120}, {"resonance", 120},
          {"leftDelayLen", 2}, {"rightDelayLen", 2}, {"wetAmp", 200},
          {"wetLeftPan", 0}, {"wetRightPan", 240}, {"feedbackAmp", 150},
          {"pingPong", 1}, {"fbSpread", 120}
      }},
      {"HP Dub Space", {
          {"dryAmp", 240}, {"dryLeftPan", 0}, {"dryRightPan", 240}, {"delayUnit", 0},
          {"filterType", 2}, {"cutoff", 70}, {"resonance", 130},
          {"leftDelayLen", 6}, {"rightDelayLen", 3}, {"wetAmp", 225},
          {"wetLeftPan", 240}, {"wetRightPan", 0}, {"feedbackAmp", 195},
          {"pingPong", 1}, {"fbSpread", 180}
      }},
      {"Send 100% Wet Dub", {
          {"dryAmp", 0}, {"dryLeftPan", 0}, {"dryRightPan", 240}, {"delayUnit", 0},
          {"filterType", 1}, {"cutoff", 110}, {"resonance", 150},
          {"leftDelayLen", 3}, {"rightDelayLen", 3}, {"wetAmp", 240},
          {"wetLeftPan", 0}, {"wetRightPan", 240}, {"feedbackAmp", 190},
          {"pingPong", 1}, {"fbSpread", 150}
      }},
  };
}

void Biquad::setRBJ(int type, double fc, double Q, double sr) {
  fc = std::clamp(fc, 20.0, sr * 0.45);
  Q = std::clamp(Q, 0.05, 10.0);
  double omega = 2.0 * kPi * fc / sr;
  double sn = std::sin(omega);
  double cs = std::cos(omega);
  double alpha = sn / (2.0 * Q);
  double inv = 1.0 / (1.0 + alpha);

  switch (type) {
  case 1: // LP
    b0 = (float)(inv * (1.0 - cs) * 0.5);
    b1 = (float)(inv * (1.0 - cs));
    b2 = (float)(inv * (1.0 - cs) * 0.5);
    break;
  case 2: // HP
    b0 = (float)(inv * (1.0 + cs) * 0.5);
    b1 = (float)(-inv * (1.0 + cs));
    b2 = (float)(inv * (1.0 + cs) * 0.5);
    break;
  case 3: // BP
    b0 = (float)(inv * alpha);
    b1 = 0.0f;
    b2 = (float)(-inv * alpha);
    break;
  default:
    b0 = 1.0f; b1 = 0.0f; b2 = 0.0f; a1 = 0.0f; a2 = 0.0f;
    return;
  }
  a1 = (float)(-2.0 * cs * inv);
  a2 = (float)((1.0 - alpha) * inv);
}

int Plugin::delayLenToSamples(int unit, int len, double bpm) const {
  double safeBpm = std::clamp(bpm, 20.0, 400.0);
  // Buzz default TPB = 4 ticks per beat
  double samplesPerTick = sampleRate * 60.0 / (safeBpm * 4.0);
  double samps = 1.0;
  switch (unit) {
  case 0: samps = len * samplesPerTick; break;              // Ticks
  case 1: samps = len * samplesPerTick / 256.0; break;      // Ticks/256
  case 2: samps = (double)len; break;                       // Samples
  case 3: samps = len * sampleRate / 1000.0; break;         // ms
  default: samps = len * samplesPerTick; break;
  }
  return std::clamp((int)std::lround(samps), 16, kMaxDelayFrames - 256);
}

void Plugin::updateFilters() {
  // Original FSM PanzerDelay filter curve (calibrated to actual sampleRate!)
  double cf = 440.0 * std::pow(8000.0 / 440.0, params.cutoff / 240.0);
  double q = 0.01 + 0.99 * (params.resonance / 240.0);
  // Original RBJ Q range 0.01..1.0 -> keep faithful, clamp low end slightly for stability
  double qSafe = std::max(0.1, q);
  filterL.setRBJ(params.filterType, cf, qSafe, sampleRate);
  filterR.setRBJ(params.filterType, cf, qSafe, sampleRate);
  filterDirty = false;
}

std::vector<std::pair<std::string, int>> Plugin::captureCurrentValues() const {
  return {
      {"dryAmp", params.dryAmp}, {"dryLeftPan", params.dryLeftPan}, {"dryRightPan", params.dryRightPan},
      {"delayUnit", params.delayUnit}, {"filterType", params.filterType}, {"cutoff", params.cutoff},
      {"resonance", params.resonance}, {"leftDelayLen", params.leftDelayLen}, {"rightDelayLen", params.rightDelayLen},
      {"wetAmp", params.wetAmp}, {"wetLeftPan", params.wetLeftPan}, {"wetRightPan", params.wetRightPan},
      {"feedbackAmp", params.feedbackAmp}, {"pingPong", params.pingPong}, {"fbSpread", params.fbSpread}
  };
}

void Plugin::rescanHost(uint32_t flags) {
  if (host && hostParams && hostParams->rescan) hostParams->rescan(host, flags);
}

void Plugin::applyPreset(int oneBasedIdx) {
  const auto *pr = bank.at(oneBasedIdx);
  if (!pr) { currentPreset = 0; return; }
  currentPreset = oneBasedIdx;
  params.dryAmp        = std::clamp(pr->get("dryAmp", 240), 0, 240);
  params.dryLeftPan    = std::clamp(pr->get("dryLeftPan", 0), 0, 240);
  params.dryRightPan   = std::clamp(pr->get("dryRightPan", 240), 0, 240);
  params.delayUnit     = std::clamp(pr->get("delayUnit", 0), 0, 3);
  params.filterType    = std::clamp(pr->get("filterType", 1), 0, 3);
  params.cutoff        = std::clamp(pr->get("cutoff", 120), 0, 240);
  params.resonance     = std::clamp(pr->get("resonance", 120), 0, 240);
  params.leftDelayLen  = std::clamp(pr->get("leftDelayLen", 3), 1, 20000);
  params.rightDelayLen = std::clamp(pr->get("rightDelayLen", 3), 1, 20000);
  params.wetAmp        = std::clamp(pr->get("wetAmp", 240), 0, 240);
  params.wetLeftPan    = std::clamp(pr->get("wetLeftPan", 240), 0, 240);
  params.wetRightPan   = std::clamp(pr->get("wetRightPan", 0), 0, 240);
  params.feedbackAmp   = std::clamp(pr->get("feedbackAmp", 150), 0, 239);
  params.pingPong      = std::clamp(pr->get("pingPong", 0), 0, 1);
  params.fbSpread      = std::clamp(pr->get("fbSpread", 120), 0, 240);
  filterDirty = true;
}

Plugin::Plugin(const clap_host_t *h) : host(h), bank("PanzerDelay") {
  bufL.assign(kMaxDelayFrames, 0.0f);
  bufR.assign(kMaxDelayFrames, 0.0f);
  bank.load(getFactoryPresets(), kPanzerKeys);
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
  writePos = 0;
  filterL.reset();
  filterR.reset();
  limEnv = 1.0f;
  filterDirty = true;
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
  case kParamDryAmp:        params.dryAmp = std::clamp(val, 0, 240); break;
  case kParamDryLeftPan:    params.dryLeftPan = std::clamp(val, 0, 240); break;
  case kParamDryRightPan:   params.dryRightPan = std::clamp(val, 0, 240); break;
  case kParamDelayUnit:     params.delayUnit = std::clamp(val, 0, 3); break;
  case kParamFilterType:    params.filterType = std::clamp(val, 0, 3); filterDirty = true; break;
  case kParamCutoff:        params.cutoff = std::clamp(val, 0, 240); filterDirty = true; break;
  case kParamResonance:     params.resonance = std::clamp(val, 0, 240); filterDirty = true; break;
  case kParamLeftDelayLen:  params.leftDelayLen = std::clamp(val, 1, 20000); break;
  case kParamRightDelayLen: params.rightDelayLen = std::clamp(val, 1, 20000); break;
  case kParamWetAmp:        params.wetAmp = std::clamp(val, 0, 240); break;
  case kParamWetLeftPan:    params.wetLeftPan = std::clamp(val, 0, 240); break;
  case kParamWetRightPan:   params.wetRightPan = std::clamp(val, 0, 240); break;
  case kParamFeedbackAmp:   params.feedbackAmp = std::clamp(val, 0, 239); break;
  case kParamPingPong:      params.pingPong = std::clamp(val, 0, 1); break;
  case kParamFbSpread:      params.fbSpread = std::clamp(val, 0, 240); break;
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
  case kParamDryAmp:        *value = params.dryAmp; return true;
  case kParamDryLeftPan:    *value = params.dryLeftPan; return true;
  case kParamDryRightPan:   *value = params.dryRightPan; return true;
  case kParamDelayUnit:     *value = params.delayUnit; return true;
  case kParamFilterType:    *value = params.filterType; return true;
  case kParamCutoff:        *value = params.cutoff; return true;
  case kParamResonance:     *value = params.resonance; return true;
  case kParamLeftDelayLen:  *value = params.leftDelayLen; return true;
  case kParamRightDelayLen: *value = params.rightDelayLen; return true;
  case kParamWetAmp:        *value = params.wetAmp; return true;
  case kParamWetLeftPan:    *value = params.wetLeftPan; return true;
  case kParamWetRightPan:   *value = params.wetRightPan; return true;
  case kParamFeedbackAmp:   *value = params.feedbackAmp; return true;
  case kParamPingPong:      *value = params.pingPong; return true;
  case kParamFbSpread:      *value = params.fbSpread; return true;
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

  // Sample-rate calibrated feedback limiter release (~40ms)
  const float limRel = std::exp(-1.0f / (float)(sampleRate * 0.04));

  for (uint32_t i = 0; i < frames; ++i) {
    while (ev_index < nevents) {
      const clap_event_header_t *hdr = process->in_events->get(process->in_events, ev_index);
      if (hdr->time > i) break;
      if (hdr->type == CLAP_EVENT_PARAM_VALUE) handleParamValue((const clap_event_param_value_t *)hdr);
      else if (hdr->type == CLAP_EVENT_MIDI) handleMidi((const clap_event_midi_t *)hdr);
      ev_index++;
    }

    if (filterDirty) updateFilters();

    const float dryOut = params.dryAmp ? (float)std::pow(2.0, (params.dryAmp / 10.0 - 24.0) / 6.0) : 0.0f;
    const float wetAmp = params.wetAmp ? (float)std::pow(2.0, (params.wetAmp / 10.0 - 24.0) / 6.0) : 0.0f;
    const float fbAmp  = (params.feedbackAmp ? (float)std::pow(2.0, (params.feedbackAmp / 10.0 - 24.0) / 6.0) : 0.0f) * 0.9999f;

    const float dryLL = dryOut * std::sqrt(1.0f - params.dryLeftPan / 240.0f);
    const float dryLR = dryOut * std::sqrt(params.dryLeftPan / 240.0f);
    const float dryRL = dryOut * std::sqrt(1.0f - params.dryRightPan / 240.0f);
    const float dryRR = dryOut * std::sqrt(params.dryRightPan / 240.0f);

    const float wetLL = wetAmp * std::sqrt(1.0f - params.wetLeftPan / 240.0f);
    const float wetLR = wetAmp * std::sqrt(params.wetLeftPan / 240.0f);
    const float wetRL = wetAmp * std::sqrt(1.0f - params.wetRightPan / 240.0f);
    const float wetRR = wetAmp * std::sqrt(params.wetRightPan / 240.0f);

    const float spreadNorm = (120.0f - params.fbSpread) / 240.0f;
    const float fbThis = fbAmp * (1.0f - std::abs(spreadNorm));
    const float fbRev  = fbAmp * spreadNorm;

    const int dL = delayLenToSamples(params.delayUnit, params.leftDelayLen, bpm);
    const int dR = delayLenToSamples(params.delayUnit, params.rightDelayLen, bpm);

    float wetL = bufL[(writePos - dL) & kDelayMask];
    float wetR = bufR[(writePos - dR) & kDelayMask];
    if (std::abs(wetL) < 1e-18f) wetL = 0.0f;
    if (std::abs(wetR) < 1e-18f) wetR = 0.0f;

    outL[i] = inL[i] * dryLL + inR[i] * dryRL + wetL * wetLL + wetR * wetRL;
    outR[i] = inL[i] * dryLR + inR[i] * dryRR + wetL * wetLR + wetR * wetRR;

    float fbL, fbR;
    if (params.pingPong) {
      fbL = inL[i] + fbThis * wetR + fbRev * wetL;
      fbR = inR[i] + fbThis * wetL + fbRev * wetR;
    } else {
      fbL = inL[i] + fbRev * wetR + fbThis * wetL;
      fbR = inR[i] + fbRev * wetL + fbThis * wetR;
    }

    if (params.filterType > 0) {
      fbL = filterL.process(fbL);
      fbR = filterR.process(fbR);
      // Clean feedback limiter (modernized CUglyLimiter for normalized [-1..1] CLAP audio)
      float peak = std::max(std::abs(fbL), std::abs(fbR));
      float targetGain = (peak > 1.0f) ? (1.0f / peak) : 1.0f;
      if (targetGain < limEnv) limEnv = targetGain;
      else limEnv = limEnv * limRel + targetGain * (1.0f - limRel);
      fbL *= limEnv;
      fbR *= limEnv;
    }

    bufL[writePos] = std::clamp(fbL, -8.0f, 8.0f);
    bufR[writePos] = std::clamp(fbR, -8.0f, 8.0f);
    writePos = (writePos + 1) & kDelayMask;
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
  filterDirty = true;
  return true;
}

static uint32_t params_count(const struct clap_plugin *) { return kParamCount; }

static bool params_info(const struct clap_plugin *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = (Plugin *)plugin->plugin_data;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_MODULATABLE;
  info->cookie = (void *)(uintptr_t)index;
  info->id = index;

  if (index >= kParamPreset) strncpy(info->module, "Presets", CLAP_NAME_SIZE);
  else if (index >= kParamFilterType && index <= kParamResonance) strncpy(info->module, "Filter", CLAP_NAME_SIZE);
  else strncpy(info->module, "Delay", CLAP_NAME_SIZE);

  switch (index) {
  case kParamDryAmp:        strncpy(info->name, "Dry Amp", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 240; return true;
  case kParamDryLeftPan:    strncpy(info->name, "Dry L Pan", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 0; return true;
  case kParamDryRightPan:   strncpy(info->name, "Dry R Pan", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 240; return true;
  case kParamDelayUnit:     strncpy(info->name, "Delay Unit", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 3; info->default_value = 0; return true;
  case kParamFilterType:    strncpy(info->name, "Filter Type", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 3; info->default_value = 1; return true;
  case kParamCutoff:        strncpy(info->name, "Cutoff", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 130; return true;
  case kParamResonance:     strncpy(info->name, "Resonance", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 140; return true;
  case kParamLeftDelayLen:  strncpy(info->name, "L Delay Len", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 1; info->max_value = 20000; info->default_value = 3; return true;
  case kParamRightDelayLen: strncpy(info->name, "R Delay Len", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 1; info->max_value = 20000; info->default_value = 3; return true;
  case kParamWetAmp:        strncpy(info->name, "Tap Amp", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 220; return true;
  case kParamWetLeftPan:    strncpy(info->name, "Wet L Pan", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 0; return true;
  case kParamWetRightPan:   strncpy(info->name, "Wet R Pan", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 240; return true;
  case kParamFeedbackAmp:   strncpy(info->name, "FB Amp", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 239; info->default_value = 185; return true;
  case kParamPingPong:      strncpy(info->name, "FB PingPong", CLAP_NAME_SIZE); info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; info->min_value = 0; info->max_value = 1; info->default_value = 1; return true;
  case kParamFbSpread:      strncpy(info->name, "FB Spread", CLAP_NAME_SIZE); info->min_value = 0; info->max_value = 240; info->default_value = 160; return true;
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
  case kParamDryAmp:
  case kParamWetAmp:
  case kParamFeedbackAmp:
    if (iv <= 0) snprintf(display, size, "-inf dB");
    else snprintf(display, size, "%.1f dB", iv / 10.0 - 24.0);
    return true;
  case kParamDryLeftPan:
  case kParamDryRightPan:
  case kParamWetLeftPan:
  case kParamWetRightPan:
    if (iv < 120) snprintf(display, size, "%d%% L", (120 - iv) * 100 / 120);
    else if (iv == 120) snprintf(display, size, "Mid");
    else snprintf(display, size, "%d%% R", (iv - 120) * 100 / 120);
    return true;
  case kParamDelayUnit:
    snprintf(display, size, "%s", kUnitNames[std::clamp(iv, 0, 3)]);
    return true;
  case kParamFilterType:
    snprintf(display, size, "%s", kFilterNames[std::clamp(iv, 0, 3)]);
    return true;
  case kParamCutoff: {
    double hz = 440.0 * std::pow(8000.0 / 440.0, std::clamp(iv, 0, 240) / 240.0);
    snprintf(display, size, "%.0f Hz", hz);
    return true;
  }
  case kParamPingPong:
    snprintf(display, size, "%s", iv ? "On" : "Off");
    return true;
  case kParamFbSpread:
    if (iv < 120) snprintf(display, size, "%d%% inside", (120 - iv) * 100 / 120);
    else if (iv == 120) snprintf(display, size, "No change");
    else snprintf(display, size, "%d%% outside", (iv - 120) * 100 / 120);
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
    .id = "org.buzzmachines.panzerdelay",
    .name = "PanzerDelay",
    .vendor = "Buzz Machines (Revival)",
    .url = "https://github.com/Gimmeapill/buzz-revival-suite",
    .manual_url = "",
    .support_url = "",
    .version = "1.0.0",
    .description = "FSM PanzerDelay CLAP Stereo Tempo-Synced Delay with LP/HP/BP Feedback Filter, PingPong, Spread, and Preset Bank",
    .features = (const char *[]){CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_DELAY, CLAP_PLUGIN_FEATURE_STEREO, nullptr}};

} // namespace PanzerDelay

static const clap_plugin_t *create_plugin(const clap_plugin_factory_t *, const clap_host_t *host, const char *plugin_id) {
  if (strcmp(plugin_id, PanzerDelay::Plugin::descriptor.id) != 0) return nullptr;
  auto *p = new PanzerDelay::Plugin(host);
  auto *cp = new clap_plugin_t;
  cp->desc = &PanzerDelay::Plugin::descriptor;
  cp->plugin_data = p;
  cp->init = [](const clap_plugin_t *p) { return ((PanzerDelay::Plugin *)p->plugin_data)->init(); };
  cp->destroy = [](const clap_plugin_t *p) { delete (PanzerDelay::Plugin *)p->plugin_data; delete p; };
  cp->activate = [](const clap_plugin_t *p, double sr, uint32_t min, uint32_t max) {
    ((PanzerDelay::Plugin *)p->plugin_data)->activate(sr, min, max); return true;
  };
  cp->deactivate = [](const clap_plugin_t *p) { ((PanzerDelay::Plugin *)p->plugin_data)->deactivate(); };
  cp->start_processing = [](const clap_plugin_t *) { return true; };
  cp->stop_processing = [](const clap_plugin_t *) {};
  cp->reset = [](const clap_plugin_t *) {};
  cp->process = [](const clap_plugin_t *p, const clap_process_t *pt) { return ((PanzerDelay::Plugin *)p->plugin_data)->process(pt); };
  cp->get_extension = [](const clap_plugin_t *p, const char *id) { return ((PanzerDelay::Plugin *)p->plugin_data)->getExtension(id); };
  cp->on_main_thread = [](const clap_plugin_t *) {};
  return cp;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = [](const clap_plugin_factory_t *) -> uint32_t { return 1; },
    .get_plugin_descriptor = [](const clap_plugin_factory_t *, uint32_t i) -> const clap_plugin_descriptor_t * {
      return i == 0 ? &PanzerDelay::Plugin::descriptor : nullptr;
    },
    .create_plugin = create_plugin};

extern "C" const void *get_factory(const char *factory_id) {
  return strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : nullptr;
}
extern "C" bool clap_init(const char *) { return true; }
extern "C" void clap_deinit() {}
extern "C" __attribute__((visibility("default")))
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clap_init, clap_deinit, get_factory};
