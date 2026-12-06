#include "Plugin.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

// Mock Stream (same as prior)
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
  std::cout << "Testing Infector State..." << std::endl;

  Plugin plugin(nullptr);
  plugin.init(); // ensure tables generated

  // Test Save
  MockStream ms;
  clap_ostream_t out;
  out.ctx = &ms;
  out.write = write_cb;

  // Need to cast to C struct if strict, but pointer cast works
  if (!plugin.stateSave(&out)) {
    std::cerr << "State Save Failed" << std::endl;
    return 1;
  }
  std::cout << "Saved " << ms.data.size() << " bytes." << std::endl;

  if (ms.data.size() < sizeof(InfectParams)) {
    std::cerr << "Saved size too small!" << std::endl;
    return 1;
  }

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

  std::cout << "State Test Passed." << std::endl;
  return 0;
}
