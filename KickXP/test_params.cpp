#include "src/Plugin.h"
#include <cstring>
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

int main() {
  std::cout << "Testing Parameter Visibility..." << std::endl;

  // Instantiate Plugin directly just to test the logic,
  // but better to use the factory to emulate host behavior closer.
  // However, we can just instantiate Plugin class since we linked sources.
  Plugin plugin(&mock_host);

  if (!plugin.init()) {
    std::cerr << "Failed to init plugin" << std::endl;
    return 1;
  }

  std::cout << "Plugin Name: " << Plugin::descriptor.name << std::endl;
  std::cout << "Plugin ID: " << Plugin::descriptor.id << std::endl;

  // Get Params Extension
  const clap_plugin_params_t *params_ext =
      (const clap_plugin_params_t *)plugin.getExtension(CLAP_EXT_PARAMS);

  if (!params_ext) {
    std::cerr << "ERROR: Params extension not found!" << std::endl;
    return 1;
  }

  // Check Count
  // We need a dummy clap_plugin_t wrapper because the extension C API expects
  // it.
  clap_plugin_t clap_plugin_wrapper;
  clap_plugin_wrapper.plugin_data = &plugin;

  uint32_t count = params_ext->count(&clap_plugin_wrapper);
  std::cout << "Parameter Count: " << count << std::endl;

  if (count == 0) {
    std::cerr << "FAILURE: Plugin reports 0 parameters." << std::endl;
  }

  // List Params
  for (uint32_t i = 0; i < count; ++i) {
    clap_param_info_t info;
    if (params_ext->get_info(&clap_plugin_wrapper, i, &info)) {
      std::cout << "Param " << i << ": " << info.name << " (ID: " << info.id
                << ")"
                << " Module: '" << info.module << "'"
                << " Flags: " << info.flags << std::endl;
    } else {
      std::cerr << "Failed to get info for param " << i << std::endl;
    }
  }

  return 0;
}
