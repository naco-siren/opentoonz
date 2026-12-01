// nt::ConvertJob (step 11.1b of doc/nexttoonz_core_noqt.md): the level
// conversions tconverter did, through the engine. In both test programs:
// an engine for rendering converts as one for levels does. What the
// written frames hold is compared with tconverter's, byte for byte, by the
// A/B tool of step 11.1a; here the tests look at the frames written, their
// sizes and the reports.

#include "engine_test_env.h"

#include "engine/ntconvertjob.h"

#include "timage_io.h"
#include "timageinfo.h"
#include "tfilepath.h"
#include "tlevel.h"
#include "tlevel_io.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;
using engine_test::scratch;

namespace {

std::string drawing(const std::string &name) {
  return project() + "/drawings/" + name;
}

// a fresh output folder for one test
std::string outDir(const std::string &name) {
  fs::path dir = fs::path(scratch()) / "convert" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir.string();
}

std::vector<std::string> files(const std::string &dir) {
  std::vector<std::string> names;
  for (const auto &entry : fs::directory_iterator(dir))
    names.push_back(entry.path().filename().string());
  std::sort(names.begin(), names.end());
  return names;
}

std::vector<std::string> numbered(const std::string &prefix, int from, int to,
                                  const std::string &ext) {
  std::vector<std::string> names;
  char buf[16];
  for (int f = from; f <= to; ++f) {
    snprintf(buf, sizeof buf, ".%04d.", f);
    names.push_back(prefix + buf + ext);
  }
  return names;
}

struct Recorder {
  std::vector<std::string> frames;  // "<number> <id> <done>"
  static void record(void *context, const nt::ConvertReport &report) {
    static_cast<Recorder *>(context)->frames.push_back(
        std::to_string(report.frame) + " " + report.frameId + " " +
        (report.done ? "done" : "failed"));
  }
};

std::unique_ptr<nt::ConvertJob> job(const std::string &source,
                                    const std::string &target,
                                    nt::Status *status = nullptr) {
  return std::unique_ptr<nt::ConvertJob>(
      engine()->newConvertJob(source.c_str(), target.c_str(), status));
}

// the size of a written frame, read back (through the image reader: a
// level reader's image info leaks the properties it clones, known issue 65)
TDimension sizeOf(const std::string &path) {
  TImageReaderP reader{TFilePath(path)};
  const TImageInfo *info = reader->getImageInfo();
  return info ? TDimension(info->m_lx, info->m_ly) : TDimension();
}

}  // namespace

TEST(ConvertJob, FullRasterToFullRaster) {
  std::string out = outDir("png_to_tif");
  nt::Status status;
  auto j = job(drawing("bg_gradient..png"), out + "/x..tif", &status);
  ASSERT_TRUE(j) << status.message();
  EXPECT_EQ(j->levelFrameCount(), 8);
  EXPECT_EQ(j->framesTotal(), 8);
  Recorder recorder;
  j->setFrameCallback(&Recorder::record, &recorder);
  nt::Status ran = j->run();
  EXPECT_TRUE(ran.ok()) << ran.message();
  EXPECT_EQ(j->framesDone(), 8);
  EXPECT_EQ(j->framesFailed(), 0);
  EXPECT_EQ(files(out), numbered("x", 1, 8, "tif"));
  ASSERT_EQ(recorder.frames.size(), 8u);
  EXPECT_EQ(recorder.frames[0], "1 0001 done");
  EXPECT_EQ(recorder.frames[7], "8 0008 done");
  EXPECT_EQ(sizeOf(out + "/x.0001.tif"), TDimension(320, 180));
}

TEST(ConvertJob, RunsOnce) {
  std::string out = outDir("once");
  auto j = job(drawing("card_main..png"), out + "/x..png");
  ASSERT_TRUE(j);
  EXPECT_TRUE(j->run().ok());
  EXPECT_EQ(j->run().code(), nt::Code::invalidArgument);
}

TEST(ConvertJob, RangePicksTheFramesAsTconverterDid) {
  {
    std::string out = outDir("range");
    auto j = job(drawing("bg_gradient..png"), out + "/x..png");
    ASSERT_TRUE(j);
    j->setRange(2, 4);
    EXPECT_EQ(j->framesTotal(), 3);
    EXPECT_TRUE(j->run().ok());
    EXPECT_EQ(files(out), numbered("x", 2, 4, "png"));
  }
  {
    std::string out = outDir("range_swapped");
    auto j = job(drawing("bg_gradient..png"), out + "/x..png");
    ASSERT_TRUE(j);
    j->setRange(4, 2);
    EXPECT_TRUE(j->run().ok());
    EXPECT_EQ(files(out), numbered("x", 2, 4, "png"));
  }
  {
    // as tconverter: starting after the last frame, every frame up to the
    // range's end
    auto j = job(drawing("bg_gradient..png"), outDir("range_after") + "/x..png");
    ASSERT_TRUE(j);
    j->setRange(20, 30);
    EXPECT_EQ(j->framesTotal(), 8);
  }
}

TEST(ConvertJob, WidthScalesFullRasterAsTconverterDid) {
  std::string out = outDir("width");
  auto j = job(drawing("bg_gradient..png"), out + "/x..png");
  ASSERT_TRUE(j);
  j->setWidth(100);
  j->setRange(1, 1);
  EXPECT_TRUE(j->run().ok());
  // a pixel more than 100 x 56, as tconverter (tests/cli)
  EXPECT_EQ(sizeOf(out + "/x.0001.png"), TDimension(101, 57));
}

TEST(ConvertJob, VectorsToFullRaster) {
  std::string out = outDir("pli_to_png");
  auto j = job(drawing("vec_circle.pli"), out + "/x..png");
  ASSERT_TRUE(j);
  EXPECT_TRUE(j->run().ok());
  EXPECT_EQ(j->framesDone(), 8);
  EXPECT_EQ(files(out), numbered("x", 1, 8, "png"));
  // known issue 62 (fixed in 11.1c): every frame was 1 x 1; now the
  // bounding box of every frame, enlarged by 2 (vector units are pixels)
  EXPECT_EQ(sizeOf(out + "/x.0001.png"), TDimension(790, 406));
}

// known issue 61: tconverter crashed (a null pointer)
TEST(ConvertJob, WidthScalesVectors) {
  std::string out = outDir("pli_width");
  auto j = job(drawing("vec_circle.pli"), out + "/x..png");
  ASSERT_TRUE(j);
  j->setWidth(200);
  nt::Status ran = j->run();
  EXPECT_TRUE(ran.ok()) << ran.message();
  EXPECT_EQ(j->framesDone(), 8);
  TDimension size = sizeOf(out + "/x.0001.png");
  EXPECT_GE(size.lx, 200);
  EXPECT_LE(size.lx, 201);
}

// known issue 60: the lzo helpers beside the program are found without an
// application object (the levels test program has none), and the new
// palette outlives the tlv writer that saves it
TEST(ConvertJob, FullRasterToToonzRaster) {
  std::string out = outDir("png_to_tlv");
  auto j = job(drawing("bg_gradient..png"), out + "/x.tlv");
  ASSERT_TRUE(j);
  nt::Status ran = j->run();
  EXPECT_TRUE(ran.ok()) << ran.message();
  EXPECT_EQ(j->framesDone(), 8);
  EXPECT_EQ(j->framesFailed(), 0);
  j.reset();
  EXPECT_EQ(files(out), (std::vector<std::string>{"x.tlv", "x.tpl"}));

  // and back
  std::string back = outDir("tlv_back");
  auto k = job(out + "/x.tlv", back + "/y..png");
  ASSERT_TRUE(k);
  EXPECT_EQ(k->levelFrameCount(), 8);
  EXPECT_TRUE(k->run().ok());
  EXPECT_EQ(k->framesDone(), 8);
  EXPECT_EQ(sizeOf(back + "/y.0001.png"), TDimension(320, 180));
}

TEST(ConvertJob, ToonzRasterToFullRaster) {
  std::string out = outDir("tlv_to_png");
  Recorder recorder;
  auto j = job(drawing("tz_rect.tlv"), out + "/x..png");
  ASSERT_TRUE(j);
  j->setFrameCallback(&Recorder::record, &recorder);
  EXPECT_TRUE(j->run().ok());
  EXPECT_EQ(j->framesFailed(), 0);
  EXPECT_EQ(files(out), numbered("x", 1, 8, "png"));
  ASSERT_FALSE(recorder.frames.empty());
  EXPECT_EQ(recorder.frames[0], "1 0001 done");
}

// tconverter registered none of these styles (decision Q11.1-A, refined):
// "Unknown color style id; id = 103"
TEST(ConvertJob, ReadsEveryStyle) {
  std::string out = outDir("vec_styles");
  nt::Status status;
  auto j = job(drawing("vec_styles.pli"), out + "/x..png", &status);
#ifdef NEXTTOONZ_ENGINE_SCENES
  // an engine for scenes registers no colorfx style, as tcleanup (the table
  // in ntengine.h). The pli reader leaks what it read when it stops on the
  // unknown style (known issue 71): not checked under the sanitizers.
#if defined(__SANITIZE_ADDRESS__)
  GTEST_SKIP() << "known issue 71";
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
  GTEST_SKIP() << "known issue 71";
#endif
#endif
  EXPECT_FALSE(j);
  EXPECT_STREQ(status.message(), "Unknown color style id; id = 103");
  return;
#endif
  ASSERT_TRUE(j) << status.message();
  EXPECT_TRUE(j->run().ok());
  EXPECT_EQ(j->framesFailed(), 0);
  EXPECT_EQ(j->framesDone(), j->levelFrameCount());
}

TEST(ConvertJob, SceneGivesTheFormatSettings) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/raster_png_basic.tnz").c_str(), &status,
      nt::SceneOpen::fileOnly));
  ASSERT_TRUE(scene) << status.message();
  std::string out = outDir("scene");
  auto j = job(drawing("bg_gradient..png"), out + "/x..tif");
  ASSERT_TRUE(j);
  j->setScene(scene.get());
  EXPECT_TRUE(j->run().ok());
  EXPECT_EQ(files(out), numbered("x", 1, 8, "tif"));
}

TEST(ConvertJob, ErrorsAsStatuses) {
  std::string out = outDir("errors");
  nt::Status status;
  EXPECT_FALSE(job(drawing("nope..png"), out + "/x..png", &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
  EXPECT_STREQ(status.message(), "nope..png level doesn't exist.");

  for (const char *ext : {"pli", "3gp"}) {
    EXPECT_FALSE(job(drawing("bg_gradient..png"), out + "/x." + ext, &status));
    EXPECT_EQ(status.code(), nt::Code::invalidArgument);
    EXPECT_EQ(std::string(status.message()),
              std::string("Cannot convert to .") + ext + " format.");
  }

  EXPECT_EQ(engine()->newConvertJob(nullptr, "x.png", &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
  EXPECT_TRUE(files(out).empty());
}
