// A plugin that cannot start (test_plugin_host.cpp, known issue 113): its
// toonz_plugin_init() keeps the host interface, as every plugin does, and
// reports a failure. What the host calls is written down in the file that
// NEXTTOONZ_FAILING_PLUGIN_LOG names. setup() uses the interface: the host
// has freed it by then.

#include <toonz_plugin.h>
#include <toonz_hostif.h>

#include <cstdio>
#include <cstdlib>

static void note(const char *what) {
  const char *path = std::getenv("NEXTTOONZ_FAILING_PLUGIN_LOG");
  if (!path) return;
  if (FILE *f = std::fopen(path, "a")) {
    std::fprintf(f, "%s\n", what);
    std::fclose(f);
  }
}

static toonz::host_interface_t *s_host = nullptr;

extern "C" {
TOONZ_EXPORT int toonz_plugin_init(toonz::host_interface_t *host) {
  note("init");
  s_host = host;
  return TOONZ_ERROR_PREREQUISITE;
}
TOONZ_EXPORT void toonz_plugin_exit() { note("exit"); }
}

static void compute(toonz_node_handle_t, const toonz_rendering_setting_t *,
                    double, toonz_tile_handle_t) {}

static int setup(toonz_node_handle_t) {
  note("setup");
  void *setupInterface = nullptr;
  return s_host->query_interface(TOONZ_UUID_SETUP, &setupInterface);
}

static toonz_nodal_rasterfx_handler_t s_handler = {
    {1, 0},  compute, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, setup,   nullptr, nullptr};

extern "C" {
TOONZ_PLUGIN_PROBE_BEGIN(TOONZ_IF_VER(1, 0))
TOONZ_PLUGIN_PROBE_DEFINE(TOONZ_PLUGIN_VER(1, 0), "failing-plugin",
                          "nexttoonz", "failing.plugin",
                          "reports a failure when it starts", "",
                          TOONZ_PLUGIN_CLASS_POSTPROCESS_SLAB, &s_handler)
TOONZ_PLUGIN_PROBE_END;
}
