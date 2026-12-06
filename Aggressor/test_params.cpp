#include "src/Plugin.h"
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <vector>

// Mock Host
const void *host_get_extension(const clap_host_t *host,
                               const char *extension_id) {
  return nullptr;
}

const clap_host_t mock_host = {
    .clap_version = CLAP_VERSION_INIT,
    .host_data = nullptr,
    .name = "TestHost",
    .vendor = "Test",
    .url = "",
    .version = "1.0",
    .get_extension = host_get_extension,
    .request_restart = [](const clap_host_t *) {},
    .request_process = [](const clap_host_t *) {},
    .request_callback = [](const clap_host_t *) {},
};

clap_event_note_t make_note(int key, float vel, uint32_t time = 0) {
  clap_event_note_t note;
  std::memset(&note, 0, sizeof(note));
  note.header.size = sizeof(clap_event_note_t);
  note.header.time = time;
  note.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  note.header.type = CLAP_EVENT_NOTE_ON;
  note.header.flags = 0;
  note.key = key;
  note.velocity = vel;
  return note;
}

clap_event_param_value_t make_param(uint32_t id, double val,
                                    uint32_t time = 0) {
  clap_event_param_value_t param;
  std::memset(&param, 0, sizeof(param));
  param.header.size = sizeof(clap_event_param_value_t);
  param.header.time = time;
  param.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  param.header.type = CLAP_EVENT_PARAM_VALUE;
  param.header.flags = 0;
  param.param_id = id;
  param.value = val;
  return param;
}

float run_render(Plugin *plugin, float *outL, int frames,
                 const std::vector<clap_event_note_t> &notes = {},
                 const std::vector<clap_event_param_value_t> &params = {}) {
  float *out_ptrs[2] = {outL, outL};
  clap_audio_buffer_t outputs = {.data32 = out_ptrs,
                                 .data64 = nullptr,
                                 .channel_count = 2,
                                 .latency = 0,
                                 .constant_mask = 0};

  std::vector<clap_event_header_t *> ptrs;
  std::vector<clap_event_note_t> note_copies = notes;
  std::vector<clap_event_param_value_t> param_copies = params;

  for (auto &n : note_copies)
    ptrs.push_back((clap_event_header_t *)&n.header);
  for (auto &p : param_copies)
    ptrs.push_back((clap_event_header_t *)&p.header);

  clap_input_events_t in_events = {
      .ctx = &ptrs,
      .size = [](const clap_input_events_t *list) -> uint32_t {
        return ((std::vector<clap_event_header_t *> *)list->ctx)->size();
      },
      .get = [](const clap_input_events_t *list,
                uint32_t index) -> const clap_event_header_t * {
        return (*((std::vector<clap_event_header_t *> *)list->ctx))[index];
      }};

  clap_process_t process = {.steady_time = 0,
                            .frames_count = (uint32_t)frames,
                            .transport = nullptr,
                            .audio_inputs = nullptr,
                            .audio_outputs = &outputs,
                            .audio_inputs_count = 0,
                            .audio_outputs_count = 1,
                            .in_events = &in_events,
                            .out_events = nullptr};

  plugin->process(&process);

  float energy = 0.0f;
  for (int i = 0; i < frames; ++i)
    energy += std::abs(outL[i]);
  return energy;
}

int main() {
  float buf[4096]; // Increased buffer size for tail

  std::cout << "--- Aggressor Verification 96k ---" << std::endl;
  Plugin plugin(&mock_host);
  if (!plugin.init())
    return 1;
  plugin.activate(96000.0, 32, 4096);

  // 1. Initial State
  std::vector<clap_event_note_t> notes = {make_note(60, 1.0f)};
  float e1 = run_render(&plugin, buf, 1024, notes);
  std::cout << "Energy (Default Params 96k): " << e1 << std::endl;

  if (e1 < 50.0f) {
    std::cout << "FAIL: Low energy on default." << std::endl;
    return 1;
  } else {
    std::cout << "PASS: Sound generated." << std::endl;
  }

  // 2. High Resonance 96k Check
  std::vector<clap_event_param_value_t> params_res = {
      make_param(kParamCutoff, 120.0), make_param(kParamResonance, 240.0),
      make_param(kParamEnvMod, 100.0), make_param(kParamDecay, 120.0)};

  // Note On
  std::vector<clap_event_note_t> notes_on = {make_note(48, 1.0f)};
  float e4 = run_render(&plugin, buf, 1024, notes_on, params_res);

  float maxVal = 0.0f;
  for (int i = 0; i < 1024; ++i)
    if (std::abs(buf[i]) > maxVal)
      maxVal = std::abs(buf[i]);

  std::cout << "Energy (High Res 96k): " << e4 << " MaxPeak: " << maxVal
            << std::endl;

  // 3. Note Off / Gate Check
  // Send Note Off
  clap_event_note_t note_off = make_note(48, 0.0f);
  note_off.header.type = CLAP_EVENT_NOTE_OFF;

  std::vector<clap_event_note_t> notes_off = {note_off};

  // Render tail
  float e5 = run_render(&plugin, buf, 4096, notes_off); // Long tail
  std::cout << "Energy (Release Tail): " << e5 << std::endl;

  // Render silence check (should be decaying)
  float e6 = run_render(&plugin, buf, 1024);
  std::cout << "Energy (Silence Check): " << e6 << std::endl;

  if (e6 < e4 * 0.5f) {
    std::cout << "PASS: Note decayed." << std::endl;
  } else {
    std::cout << "FAIL: Note stuck? (Energy: " << e6 << ")" << std::endl;
  }

  return 0;
}
