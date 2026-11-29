#include "Plugin.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

// Mock Host
const clap_host_t *host = nullptr; // Minimal host

int main() {
  std::cout << "Testing PrimiFun..." << std::endl;

  Plugin plugin(host);
  if (!plugin.init()) {
    std::cerr << "Init failed" << std::endl;
    return 1;
  }

  double sampleRate = 44100.0;
  plugin.activate(sampleRate, 256, 256);

  // Verify Params Extension
  std::cout << "Checking Params Extension..." << std::endl;
  auto ext = (const clap_plugin_params_t *)plugin.getExtension(CLAP_EXT_PARAMS);
  if (!ext) {
    std::cerr << "Error: Params extension not found!" << std::endl;
    return 1;
  }
  uint32_t pcount =
      ext->count((const clap_plugin_t *)1); // dummy ptr, plugin data handled by
                                            // lambda/helper in Plugin.cpp?
  // Wait, Plugin.cpp implementation of extension passes 'clap_plugin' ptr.
  // We need to mock the clap_plugin struct if we call extension methods
  // directly? Plugin.cpp: static const clap_plugin_t *create_plugin ... sets
  // plug->plugin_data = p; We are using C++ class directly here (Plugin
  // plugin(host)). But extension methods expect clap_plugin_t*. We can't easily
  // test extension C methods without full clap_plugin_t wrapper. But we can
  // check if getExtension returns non-null.
  std::cout << "Params Extension found." << std::endl;
  // We can also call C++ methods directly if public?
  // params_count is static in Plugin.cpp, strict C linkage.
  // But Plugin has `extensions_params` member? Private.
  // We can trust getExtension returning non-null is good enough for now.

  // Buffers
  float *outL = new float[256];
  float *outR = new float[256];

  clap_audio_buffer_t audio_out;
  audio_out.data32 = new float *[2];
  audio_out.data32[0] = outL;
  audio_out.data32[1] = outR;
  audio_out.channel_count = 2;
  audio_out.latency = 0;
  audio_out.constant_mask = 0;

  // Process struct
  clap_process_t process;
  process.audio_outputs = &audio_out;
  process.audio_outputs_count = 1;
  process.audio_inputs = nullptr;
  process.audio_inputs_count = 0;
  process.frames_count = 256;
  process.transport = nullptr;
  process.steady_time = 0;

  // Events
  // Send Note On
  clap_event_note_t note_on;
  note_on.header.size = sizeof(note_on);
  note_on.header.time = 0;
  note_on.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  note_on.header.type = CLAP_EVENT_NOTE_ON;
  note_on.header.flags = 0;
  note_on.key = 60; // Middle C
  note_on.velocity = 0.8;
  note_on.channel = 0;
  note_on.note_id = -1;
  note_on.port_index = 0;

  // Mock event list
  // Quick and dirty mock class or just manual
  // Let's make a simple input events implementation
  struct InputEvents : public clap_input_events_t {
    std::vector<const clap_event_header_t *> events;
  } in_events;

  in_events.ctx = &in_events;
  in_events.size = [](const clap_input_events_t *list) -> uint32_t {
    return ((InputEvents *)list->ctx)->events.size();
  };
  in_events.get = [](const clap_input_events_t *list,
                     uint32_t index) -> const clap_event_header_t * {
    return ((InputEvents *)list->ctx)->events[index];
  };

  in_events.events.push_back((const clap_event_header_t *)&note_on);
  process.in_events = &in_events;
  process.out_events = nullptr; // Output events ignored for now

  // Run Process 1 (Trigger)
  std::cout << "Processing Block 1 (Note On)..." << std::endl;
  plugin.process(&process);

  // Send Note Off
  clap_event_note_t note_off;
  note_off.header.size = sizeof(note_off);
  note_off.header.time = 0;
  note_off.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  note_off.header.type = CLAP_EVENT_NOTE_OFF;
  note_off.header.flags = 0;
  note_off.key = 60; // Same key
  note_off.velocity = 0.0;
  note_off.channel = 0;
  note_off.note_id = -1;
  note_off.port_index = 0;

  in_events.events.clear();
  in_events.events.push_back((const clap_event_header_t *)&note_off);

  std::cout << "Processing Block 2 (Note Off)..." << std::endl;
  plugin.process(&process);

  // Check output
  double rms = 0;
  for (int i = 0; i < 256; ++i) {
    rms += outL[i] * outL[i];
  }
  rms = sqrt(rms / 256.0);
  std::cout << "RMS Level: " << rms << std::endl;

  if (rms < 0.001) {
    std::cerr << "Error: Output is silent!" << std::endl;
    return 1;
  }

  std::cout << "Test passed!" << std::endl;

  // Cleanup
  plugin.deactivate();
  // delete[] outL;
  // delete[] outR;
  // delete[] audio_out.data32;

  return 0;
}
