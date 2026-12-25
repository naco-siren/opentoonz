#pragma once

// The plugins of the tests, loaded once for the process, as the programs do.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "fxplugins/pluginloader.h"
#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tfx.h"
#include "tsystem.h"

#include <cstdlib>
#include <string>

const char *const kIds[] = {"libblur.plugin", "geom.plugin", "multi1.plugin",
                            "multi2.plugin"};

class PluginHost : public ::testing::Test {
protected:
  // what the plugin that cannot start was asked for (failing_plugin.cpp)
  static std::string &failingLog() {
    static std::string path;
    return path;
  }

  static void SetUpTestSuite() {
    if (!failingLog().empty()) return;
    const TFilePath dir = TEnv::getStuffDir() + "plugins";
    // (in a folder: they are looked for in folders of any depth)
    const TFilePath to = dir + "samples";
    TSystem::mkDir(to);
    for (const char *name : {"blur", "geom", "multi", "failing"}) {
      const std::string file = std::string(name) + ".plugin";
      TSystem::copyFile(to + file, TFilePath(NEXTTOONZ_TEST_PLUGINS_DIR) + file);
    }
    failingLog() = ::to_string((dir + "failing.log").getWideString());
#ifdef _WIN32
    _putenv_s("NEXTTOONZ_FAILING_PLUGIN_LOG", failingLog().c_str());
#else
    setenv("NEXTTOONZ_FAILING_PLUGIN_LOG", failingLog().c_str(), 1);
#endif
    PluginLoader::load();
  }

  static TFx *create(const std::string &id) {
    return PluginLoader::create_host("_plg_" + id);
  }
};
