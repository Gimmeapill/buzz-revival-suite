#include "src/Plugin.h"
#include <iostream>
#include <vector>

// Mock Host
const clap_host_t *mock_host = nullptr;

int main() {
  std::cout << "Testing Infector Parameters..." << std::endl;
  Plugin plugin(mock_host);

  if (!plugin.init()) {
    std::cerr << "Init failed" << std::endl;
    return 1;
  }

  plugin.activate(96000.0, 32, 512);

  // Simulate some process
  clap_process_t process;
  process.frames_count = 256;
  process.transport = nullptr;

  float outL[256];
  float outR[256];
  float *outputs[2] = {outL, outR};

  clap_audio_buffer_t audio_out;
  audio_out.data32 = outputs;
  audio_out.channel_count = 2;
  process.audio_outputs = &audio_out;
  process.audio_outputs_count = 1;
  process.audio_inputs = nullptr;
  process.audio_inputs_count = 0;

  clap_input_events_t events;
  events.ctx = nullptr;
  events.size = [](const clap_input_events_t *) { return 0u; };
  events.get = [](const clap_input_events_t *, uint32_t) {
    return (const clap_event_header_t *)nullptr;
  };
  process.in_events = &events;

  clap_output_events_t out_events;
  out_events.ctx = nullptr;
  out_events.try_push = [](const clap_output_events_t *,
                           const clap_event_header_t *) { return true; };
  process.out_events = &out_events;

  // Run process
  plugin.process(&process);

  std::cout << "Process 1 completed." << std::endl;

  // Trigger note
  clap_event_note_t noteOn;
  noteOn.header.size = sizeof(noteOn);
  noteOn.header.type = CLAP_EVENT_NOTE_ON;
  noteOn.header.time = 0;
  noteOn.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  noteOn.header.flags = 0;
  noteOn.key = 60;
  noteOn.velocity = 0.8;

  // Mock event retrieval
  process.in_events = &events;
  events.size = [](const clap_input_events_t *) { return 1u; };
  events.get = [](const clap_input_events_t *ctx, uint32_t index) {
    if (index == 0)
      return (const clap_event_header_t *)ctx->ctx; // Hack: pass note via ctx
    return (const clap_event_header_t *)nullptr;
  };
  events.ctx =
      &noteOn; // Passing the note event through ctx pointer for the lambda

  plugin.process(&process);
  std::cout << "Process 2 completed." << std::endl;

  plugin.deactivate();

  std::cout << "Test passed." << std::endl;
  return 0;
}
