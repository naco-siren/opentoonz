// nt::RenderJob writing files (step 11c of doc/nexttoonz_core_noqt.md): what
// tcomposer renders, with its defaults from the output settings, the frame
// reports in both callback modes (decision Q11-B), and the cases tcomposer
// waited for ever on. The pixels are the golden tests' business (tcomposer
// renders them through this job).

#include "engine_test_env.h"

#include "engine/ntrenderjob.h"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;

namespace {

std::unique_ptr<nt::Scene> openPngScene() {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/raster_png_basic.tnz").c_str(), &status));
  EXPECT_TRUE(scene) << status.message();
  return scene;
}

fs::path outDir(const std::string &name) {
  fs::path dir = fs::path(engine_test::scratch()) / "out" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

std::set<int> framesIn(const fs::path &dir) {
  std::set<int> frames;
  for (const auto &f : fs::directory_iterator(dir)) {
    std::string name = f.path().filename().string();  // x.0003.png
    size_t dot = name.find('.');
    if (dot != std::string::npos) frames.insert(std::stoi(name.substr(dot + 1, 4)));
  }
  return frames;
}

struct Reports {
  std::mutex mutex;
  std::set<int> done;
  int failed = 0;
  std::set<std::thread::id> threads;
  std::string firstFile;
};

void record(void *context, const nt::FrameReport &report) {
  Reports &r = *static_cast<Reports *>(context);
  std::lock_guard<std::mutex> lock(r.mutex);
  if (report.done)
    r.done.insert(report.frame);
  else
    ++r.failed;
  r.threads.insert(std::this_thread::get_id());
  if (r.firstFile.empty()) r.firstFile = report.file;
}

}  // namespace

TEST(RenderJob, RendersTheOutputRangeWithTheMainThreadReports) {
  auto scene = openPngScene();
  ASSERT_TRUE(scene);
  fs::path dir = outDir("all");
  nt::Status status;
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), &status));
  ASSERT_TRUE(job) << status.message();
  EXPECT_EQ(fs::path(job->outputPath()), dir / "x.png");

  Reports reports;
  job->setFrameCallback(record, &reports);  // main thread, the default
  job->setThreadCount(4);
  nt::Status rendered = job->run();
  EXPECT_TRUE(rendered.ok()) << rendered.message();
  EXPECT_EQ(job->framesTotal(), 8);
  EXPECT_EQ(job->framesDone(), 8);
  EXPECT_EQ(job->framesFailed(), 0);
  EXPECT_EQ(framesIn(dir), (std::set<int>{1, 2, 3, 4, 5, 6, 7, 8}));
  // every report arrived before run() returned, on this (the main) thread
  EXPECT_EQ(reports.done, (std::set<int>{1, 2, 3, 4, 5, 6, 7, 8}));
#if defined(NEXTTOONZ_WITH_QT) || defined(__APPLE__)
  EXPECT_EQ(reports.threads,
            (std::set<std::thread::id>{std::this_thread::get_id()}));
#else
  // without Qt and not on Apple no main thread dispatcher is installed
  // (engine_test_main.cpp): posted work runs where it is posted
  // (tthreadmessage.h), on the render threads
  EXPECT_EQ(reports.threads.count(std::this_thread::get_id()), 0u);
#endif
  EXPECT_EQ(fs::path(reports.firstFile).parent_path(), dir);
}

TEST(RenderJob, RangeStepAndRenderThreadReports) {
  auto scene = openPngScene();
  ASSERT_TRUE(scene);
  fs::path dir = outDir("range");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  ASSERT_TRUE(job);
  Reports reports;
  job->setFrameCallback(record, &reports, nt::CallbackThread::render);
  job->setRange(2, 7);
  job->setStep(2);
  job->setThreadCount(nt::threadsSingle);
  EXPECT_EQ(job->threadCount(), 1);
  EXPECT_TRUE(job->run().ok());
  EXPECT_EQ(framesIn(dir), (std::set<int>{2, 4, 6}));
  EXPECT_EQ(reports.done, (std::set<int>{2, 4, 6}));
  EXPECT_EQ(reports.threads.count(std::this_thread::get_id()), 0u);
}

TEST(RenderJob, DefaultsComeFromTheOutputSettings) {
  auto scene = openPngScene();
  ASSERT_TRUE(scene);
  std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(nullptr, nullptr));
  ASSERT_TRUE(job);
  EXPECT_STREQ(job->outputPath(), scene->output().path);
  // threadsIndex 2 (all), maxTileSizeIndex 0 (none), no multimedia
  EXPECT_EQ(job->threadCount(), int(std::thread::hardware_concurrency()));
  EXPECT_EQ(job->maxTileSize(), 0);
  EXPECT_EQ(job->multimedia(), 0);
  job->setMaxTileSize(nt::tilesSmall);
  EXPECT_GT(job->maxTileSize(), 0);
  job->setMaxTileSize(nt::tilesNone);
  EXPECT_EQ(job->maxTileSize(), 0);
}

TEST(RenderJob, TheOutputPathIsDecoded) {
  auto scene = openPngScene();
  ASSERT_TRUE(scene);
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob("+outputs/copy.tif", nullptr));
  ASSERT_TRUE(job);
  // the folder aliases, as the scene's decodeFilePath() expands them (in
  // the folders; a $scenename in the file name stays as it is, as it did
  // for tcomposer)
  EXPECT_EQ(fs::path(job->outputPath()),
            fs::path(project()) / "outputs" / "copy.tif");
}

// tcomposer waited for ever on these
TEST(RenderJob, AnEmptyRangeOrAStepUnder1RendersNothing) {
  auto scene = openPngScene();
  ASSERT_TRUE(scene);
  fs::path dir = outDir("nothing");
  for (int c = 0; c < 2; ++c) {
    SCOPED_TRACE(c);
    std::unique_ptr<nt::RenderJob> job(
        scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
    ASSERT_TRUE(job);
    if (c == 0)
      job->setRange(5, 2);
    else
      job->setStep(0);
    nt::Status status = job->run();
    EXPECT_EQ(status.code(), nt::Code::invalidArgument) << status.message();
    EXPECT_EQ(job->framesDone(), 0);
  }
  EXPECT_TRUE(framesIn(dir).empty());
}
