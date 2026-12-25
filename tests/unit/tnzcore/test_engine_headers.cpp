// The engine API's headers (include/engine/, step 11b of
// doc/nexttoonz_core_noqt.md) compile in both builds, the one without Qt
// and the iPad simulator included: they take no Qt and no core headers
// (decision D3). Only what the headers define inline is used here; the
// library itself (nexttoonzengine) is tested in tests/unit/engine/.

#include <gtest/gtest.h>

#include "engine/ntcleanupjob.h"
#include "engine/ntconvertjob.h"
#include "engine/ntengine.h"
#include "engine/ntexport.h"
#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "engine/ntstatus.h"

// the codes are the exit codes of the nexttoonz command line
static_assert(int(nt::Code::ok) == 0, "");
static_assert(int(nt::Code::invalidArgument) == 2, "");
static_assert(int(nt::Code::badInput) == 3, "");
static_assert(int(nt::Code::environment) == 4, "");
static_assert(int(nt::Code::internal) == 5, "");

TEST(EngineHeaders, PlainValuesHaveTheirDefaults) {
  nt::PixelBuffer buffer;
  EXPECT_EQ(buffer.width, 0);
  EXPECT_EQ(buffer.format, nt::PixelFormat::rgba8);
  EXPECT_EQ(buffer.flags, unsigned(nt::premultiplied));
  EXPECT_EQ(buffer.data, nullptr);

  nt::OutputInfo output;
  EXPECT_EQ(output.from, 1);
  EXPECT_EQ(output.step, 1);
  EXPECT_EQ(output.bpp, 32);
  EXPECT_EQ(output.path, nullptr);

  nt::ConvertReport converted;
  EXPECT_EQ(converted.frame, 0);
  EXPECT_STREQ(converted.frameId, "");
  EXPECT_FALSE(converted.done);

  nt::FrameReport report;
  EXPECT_EQ(report.column, -1);
  EXPECT_FALSE(report.done);
  EXPECT_STREQ(report.file, "");
  EXPECT_EQ(report.buffer, nullptr);
  EXPECT_STREQ(report.bufferPixels, "");
  EXPECT_STREQ(report.noBuffer, "");
  static_assert(int(nt::Output::files) == 0, "");
  static_assert(nt::threadsFromSettings == 0 && nt::tilesFromSettings == 0,
                "");

  nt::EngineConfig config;
  EXPECT_EQ(config.programPath, nullptr);
  EXPECT_EQ(config.systemPaths, nullptr);
  EXPECT_EQ(config.log, nullptr);
  EXPECT_EQ(config.loadPlugins, nullptr);
  EXPECT_EQ(config.use, nt::EngineUse::render);
  static_assert(int(nt::EngineUse::scenes) == 2 &&
                    int(nt::SceneOpen::noResources) == 2 &&
                    int(nt::CleanupEvent::levelDone) == 6,
                "");
  static_assert(int(nt::EngineUse::levels) == 1 &&
                    int(nt::SceneOpen::fileOnly) == 1,
                "");
}
