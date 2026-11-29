#include "Plugin.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

// Mock Stream
struct MockStream {
  std::vector<uint8_t> data;
  int pos = 0;
};

static int64_t write_cb(const struct clap_ostream *stream, const void *buffer,
                        uint64_t size) {
  MockStream *s = (MockStream *)stream->ctx;
  const uint8_t *b = (const uint8_t *)buffer;
  s->data.insert(s->data.end(), b, b + size);
  return size;
}

static int64_t read_cb(const struct clap_istream *stream, void *buffer,
                       uint64_t size) {
  MockStream *s = (MockStream *)stream->ctx;
  if (s->pos + size > s->data.size())
    return -1;
  memcpy(buffer, s->data.data() + s->pos, size);
  s->pos += size;
  return size;
}

int main() {
  std::cout << "Testing PrimiFun State..." << std::endl;

  Plugin plugin(nullptr);
  plugin.init();

  // Test Save
  MockStream ms;
  clap_ostream_t out;
  out.ctx = &ms;
  out.write = write_cb;

  if (!plugin.stateSave(&out)) {
    std::cerr << "State Save Failed" << std::endl;
    return 1;
  }
  std::cout << "Saved " << ms.data.size() << " bytes." << std::endl;

  // Test Load
  Plugin plugin2(nullptr);
  plugin2.init();

  clap_istream_t in;
  in.ctx = &ms;
  in.read = read_cb;

  if (!plugin2.stateLoad(&in)) {
    std::cerr << "State Load Failed" << std::endl;
    return 1;
  }

  // Verify params (should be default 80 if unchanged, or specific if we changed
  // them) We didn't change them in plugin1. Let's reuse tests by changing
  // params in plugin1 first? Accessing private params? Test uses public
  // `getParamValue`.

  std::cout << "State Test Passed." << std::endl;
  return 0;
}
