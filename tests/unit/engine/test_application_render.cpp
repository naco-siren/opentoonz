// What the application's Render command gives (application_render.h), for
// each thing it does otherwise than tcomposer: the table of section 9.16 of
// doc/nexttoonz_core_noqt.md. The frames are pinned
// (data/application_render.<platform>.txt, written with
// NEXTTOONZ_PINNED_WRITE=1), and next to them what tcomposer's way gives for
// the same scenes: since known issue 104 was fixed, the same frames and the
// same two eyes. Since step 20.1c the application renders through
// nt::RenderJob (RenderWay::application), which is held to the same here.

#include "application_render.h"
#include "engine_test_env.h"

#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"
#include "engine/ntsceneaccess.h"

#include "tfx.h"
#include "timage_io.h"
#include "tconvert.h"
#include "tpassivecachemanager.h"
#include "trasterfx.h"
#include "tthreadmessage.h"

#include "toonz/fxdag.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txsheet.h"
#include "toutputproperties.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using application_render::Options;
using application_render::Render;
using engine_test::engine;
using engine_test::project;

namespace {

typedef std::function<void(ToonzScene &)> Change;

std::unique_ptr<ToonzScene> load(const std::string &name) {
  const TFilePath path(project() + "/scenes/" + name + ".tnz");
  EXPECT_TRUE(TProjectManager::instance()->loadSceneProject(path));
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(path);
  return scene;
}

TOutputProperties &output(ToonzScene &scene) {
  return *scene.getProperties()->getOutputProperties();
}

void changeSettings(ToonzScene &scene,
                    const std::function<void(TRenderSettings &)> &change) {
  TRenderSettings rs = output(scene).getRenderSettings();
  change(rs);
  output(scene).setRenderSettings(rs);
}

fs::path outDir(const std::string &name) {
  fs::path dir = fs::path(engine_test::scratch()) / "application" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

struct Case {
  const char *name, *scene, *type;
  Change change;     // of the scene, after it is loaded
  bool files;        // written and read back; otherwise the frames as they
                     // would get to the writer
  bool precompute = true;
  int threads     = 1;
};

Change stretch(int from, int to, int step = 1) {
  return [=](ToonzScene &scene) {
    changeSettings(scene, [=](TRenderSettings &rs) {
      rs.m_timeStretchFrom = from;
      rs.m_timeStretchTo   = to;
    });
    int r0, r1, old;
    output(scene).getRange(r0, r1, old);
    output(scene).setRange(r0, r1, step);
  };
}

Change multimedia(int mode) {
  return [=](ToonzScene &scene) { output(scene).setMultimediaRendering(mode); };
}

// "Cache" in the fx schematic, on every fx. The manager asks for a
// description of the tree under each, which the application makes
// (toonz/cachefxcommand.cpp) to see what has changed; nothing does here.
void cacheFxs(ToonzScene &scene) {
  TPassiveCacheManager::instance()->setTreeDescriptor(
      [](std::string &out, const TFxP &) { out = "a tree"; });
  std::set<TFx *> fxs;
  scene.getXsheet()->getFxDag()->getInternalFxs()->getFxs(fxs);
  EXPECT_FALSE(fxs.empty());
  for (TFx *fx : fxs) {
    TPassiveCacheManager::instance()->enableCache(fx);
    EXPECT_TRUE(TPassiveCacheManager::instance()->cacheEnabled(fx));
  }
}

const std::vector<Case> &cases() {
  static const std::vector<Case> all = {
      // the time stretch: other frames than tcomposer's
      {"stretch_to_twice", "output_stretch", "png", {}, true},
      {"stretch_to_half", "output_stretch", "png", stretch(50, 25), true},
      {"stretch_100_to_30", "output_stretch", "png", stretch(100, 30), true},
      {"stretch_by_threes", "output_stretch", "png", stretch(24, 40, 3), true},
      {"stretch_fields", "output_stretch", "png",
       [](ToonzScene &scene) {
         changeSettings(scene, [](TRenderSettings &rs) {
           rs.m_fieldPrevalence = TRenderSettings::EvenField;
         });
       },
       true},
      // the right eye: half a frame later than the left one
      {"stereo", "output_stereo", "png", {}, true},
      {"stereo_stretch", "output_stereo", "png", stretch(25, 50), true},
      // a movie type without an alpha channel: an opaque background
      {"opaque_mp4", "output_opaque", "mp4", {}, false},
      {"translucent_png", "output_opaque", "png", {}, true},
      // "Precompute" off, and on (which is tcomposer's)
      {"precompute_off", "fx_blur_over_colorcard", "png", {}, true, false},
      {"precompute_on", "fx_blur_over_colorcard", "png", {}, true, true},
      {"precompute_off_4", "fx_blur_over_colorcard", "png", {}, true, false, 4},
      // the fxs' cache, which tcomposer turns off
      {"cached_fxs", "fx_blur_over_colorcard", "png", cacheFxs, true},
      // a level of its own for each column or layer
      {"columns", "pegbar_hierarchy", "png", multimedia(1), true},
      {"layers", "fx_blur_over_colorcard", "png", multimedia(2), true},
      {"columns_stretch", "output_stretch", "png", multimedia(1), true},
  };
  return all;
}

// Every picture of the folder, read back.
std::string filesIn(const fs::path &dir, const std::string &name) {
  std::vector<fs::path> files;
  for (const auto &f : fs::directory_iterator(dir)) files.push_back(f.path());
  std::sort(files.begin(), files.end());
  std::string out;
  for (const fs::path &f : files)
    out += name + " file " + f.filename().string() + " " +
           application_render::fileHash(TFilePath(f.wstring())) + "\n";
  return out;
}

std::string describe(const Case &c, Render render) {
  const std::string name = c.name;
  std::string out;
  if (render.schematicMaximum >= 0)
    out += name + " schematic " + std::to_string(render.schematic.size()) +
           " of " + std::to_string(render.schematicMaximum) + "\n";
  out += name + " dialog " + std::to_string(render.dialogTotal) + "\n";
  // several threads end the frames in any order
  if (c.threads > 1)
    std::sort(render.reported.begin(), render.reported.end());
  out += name + " frames";
  for (const auto &f : render.reported)
    out += " " + std::to_string(f.first) +
           (f.second < 0 ? "" : ":" + std::to_string(f.second));
  out += "\n";
  for (const auto &p : render.pixels) {
    out += name + " pixels " + std::to_string(p.first) + " " + p.second.left;
    if (!p.second.right.empty()) out += " " + p.second.right;
    out += "\n";
  }
  return out;
}

//-----------------------------------------------------------------------------
// The same through the engine, as toonz/rendercommand.cpp has it

struct EngineRender {
  Render &out;
  std::mutex mutex;
  std::vector<std::string> ends;
};

void onPrepare(void *context, const nt::PrepareReport &report) {
  Render &out = static_cast<EngineRender *>(context)->out;
  if (report.columns) {
    out.dialogTotal = report.frames * report.columns;
    return;
  }
  out.schematicMaximum = report.frames - 1;
  if (report.prepared < report.frames)
    out.schematic.push_back(report.prepared);
  else
    EXPECT_EQ((int)out.schematic.size(), report.frames);
}

void onFrame(void *context, const nt::FrameReport &report) {
  EngineRender &render = *static_cast<EngineRender *>(context);
  std::lock_guard<std::mutex> lock(render.mutex);
  render.out.reported.push_back({report.frame - 1, report.column});
  if (!report.done) ++render.out.failed;
  if (!report.buffer) return;
  application_render::Pixels pixels;
  pixels.left  = report.bufferPixels;
  pixels.right = report.bufferPixelsRight;
  const nt::PixelBuffer &buffer = *report.buffer;
  const std::uint8_t *corner =
      buffer.data + (buffer.height - 1) * buffer.stride;
  for (int i = 0; i < 4; ++i) pixels.corner[i] = corner[i];
  render.out.pixels[report.frame - 1] = pixels;
}

void onEnd(void *context, const nt::EndReport &report) {
  EngineRender &render = *static_cast<EngineRender *>(context);
  render.ends.push_back(std::to_string(report.column) +
                        (report.done ? " " : " failed ") + report.file);
}

void renderByTheEngine(ToonzScene &scene, const Options &options,
                       Render &out) {
  nt::Status status;
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), &scene, &status));
  ASSERT_TRUE(adopted) << status.message();
  const std::string path = ::to_string(options.path.getWideString());
  std::unique_ptr<nt::RenderJob> job(
      adopted->newRenderJob(path.c_str(), &status));
  ASSERT_TRUE(job) << status.message();
  EngineRender render{out};
  job->setWay(nt::RenderWay::application);
  job->setPrecompute(options.precompute);
  if (options.threads) job->setThreadCount(options.threads);
  job->setOutput(options.writeFiles ? nt::Output::filesAndBuffers
                                    : nt::Output::buffers);
  job->setPrepareCallback(&onPrepare, &render);
  job->setFrameCallback(&onFrame, &render, nt::CallbackThread::render);
  job->setEndCallback(&onEnd, &render);
  const TPixel32 background = scene.getProperties()->getBgColor();
  status                    = job->start();
  ASSERT_TRUE(status.ok()) << status.message();
  // the scene is as it was already, whatever is still being rendered
  EXPECT_EQ(scene.getProperties()->getBgColor(), background);
  EXPECT_TRUE(job->wait());
  EXPECT_TRUE(job->status().ok()) << job->status().message();
  if (out.schematicMaximum >= 0) {
    EXPECT_EQ(job->framesTotal(), (int)out.schematic.size());
    int r0, r1, step;
    output(scene).getRange(r0, r1, step);
    out.dialogTotal = ((job->framesTotal() - 1) / step) + 1;
    ASSERT_EQ(render.ends.size(), 1u);
    if (options.writeFiles) {
      EXPECT_EQ(render.ends[0], "-1 " + path);
    }
  } else {
    ASSERT_FALSE(render.ends.empty());
    for (int i = 0; i + 1 < (int)render.ends.size(); ++i)
      EXPECT_EQ(render.ends[i], std::to_string(i) + " ");
    EXPECT_EQ(render.ends.back(), "-1 ");
  }
}

//-----------------------------------------------------------------------------

enum Way { theReference, theEngine };

struct Rendered {
  std::string text;
  Render render;
};

Rendered renderAs(const Case &c, Way way = theReference) {
  Rendered r;
  std::unique_ptr<ToonzScene> scene = load(c.scene);
  if (c.change) c.change(*scene);
  const TPixel32 background = scene->getProperties()->getBgColor();
  const fs::path dir =
      outDir(std::string(c.name) + (way == theEngine ? "_engine" : ""));
  Options options;
  options.path       = TFilePath((dir / (std::string("x.") + c.type)).wstring());
  options.writeFiles = c.files;
  options.precompute = c.precompute;
  options.threads    = c.threads;
  TPassiveCacheManager::instance()->setEnabled(true);
  if (way == theEngine)
    renderByTheEngine(*scene, options, r.render);
  else
    EXPECT_TRUE(application_render::render(scene.get(), options, r.render));
  EXPECT_EQ(r.render.failed, 0);
  EXPECT_TRUE(TPassiveCacheManager::instance()->isEnabled());
  // the background is the scene's again
  EXPECT_EQ(scene->getProperties()->getBgColor(), background);
  r.text = describe(c, r.render) + filesIn(dir, c.name);
  TPassiveCacheManager::instance()->reset();  // as for another scene
  return r;
}

//-----------------------------------------------------------------------------

void keepHash(void *context, const nt::FrameReport &report) {
  std::string &out = *static_cast<std::string *>(context);
  out += " " + std::to_string(report.frame) + " " + report.bufferPixels;
  if (*report.bufferPixelsRight)
    out += " " + std::string(report.bufferPixelsRight);
}

// tcomposer's way, for the three scenes
std::string tcomposers(const std::string &name) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/" + name + ".tnz").c_str(), &status));
  EXPECT_TRUE(scene) << status.message();
  if (!scene) return "";
  std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(nullptr, &status));
  std::string out;
  job->setOutput(nt::Output::buffers);
  job->setThreadCount(nt::threadsSingle);
  job->setFrameCallback(&keepHash, &out);
  EXPECT_TRUE(job->run().ok());
  return "tcomposer " + name + out + "\n";
}

std::string platform() {
#if defined(__APPLE__) && defined(__aarch64__)
  return "macos_arm64";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__linux__)
  return "linux";
#else
  return "other";
#endif
}

const Case &named(const std::string &name) {
  for (const Case &c : cases())
    if (c.name == name) return c;
  throw std::runtime_error(name);
}

std::vector<int> framesOf(const Render &render) {
  std::vector<int> out;
  for (const auto &f : render.reported) out.push_back(f.first);
  return out;
}

}  // namespace

//=============================================================================

TEST(ApplicationRender, IsPinned) {
  std::string out;
  for (const Case &c : cases()) {
    SCOPED_TRACE(c.name);
    out += renderAs(c).text;
  }
  for (const char *name : {"output_stretch", "output_stereo", "output_opaque"})
    out += tcomposers(name);

  const std::string path = std::string(NEXTTOONZ_ENGINE_DATA_DIR) +
                           "/application_render." + platform() + ".txt";
  if (std::getenv("NEXTTOONZ_PINNED_WRITE")) {
    std::ofstream(path, std::ios::binary) << out;
    return;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in.good())
    GTEST_SKIP() << "no pinned file for this platform yet: " << path;
  std::stringstream pinned;
  pinned << in.rdbuf();
  EXPECT_EQ(out, pinned.str());
}

// Byte for byte: the pixels, the files, what the dialogs show.
TEST(ApplicationRender, TheEngineGivesTheSame) {
  std::vector<Case> all = cases();
  all.push_back({"jpeg", "output_opaque", "jpg", {}, true});
  all.push_back({"threads_4", "output_stretch", "png", {}, true, true, 4});
  for (const Case &c : all) {
    SCOPED_TRACE(c.name);
    const Rendered reference = renderAs(c);
    EXPECT_FALSE(reference.render.reported.empty());
    EXPECT_EQ(renderAs(c, theEngine).text, reference.text);
    const fs::path dir = fs::path(engine_test::scratch()) / "application";
    for (const auto &f : fs::directory_iterator(dir / c.name)) {
      auto bytes = [](const fs::path &path) {
        std::ifstream in(path, std::ios::binary);
        std::stringstream s;
        s << in.rdbuf();
        return s.str();
      };
      EXPECT_EQ(bytes(dir / (std::string(c.name) + "_engine") /
                      f.path().filename()),
                bytes(f.path()))
          << f.path();
    }
  }
  EXPECT_EQ(TImageWriter::getBackgroundColor(),
            Preferences::instance()->getRasterBackgroundColor());
}

namespace {

// Passes its input on: the first frame at once, the others only after a
// cancel and time enough for the render to have stopped writing.
class AfterTheCancelFx final : public TRasterFx {
  FX_DECLARATION(AfterTheCancelFx)
  TRasterFxPort m_input;

public:
  static std::atomic<int> s_first;
  static std::atomic<bool> s_canceled;

  AfterTheCancelFx() { addInputPort("Source", m_input); }

  bool doGetBBox(double frame, TRectD &bBox,
                 const TRenderSettings &info) override {
    return m_input->doGetBBox(frame, bBox, info);
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame,
                 const TRenderSettings &info) override {
    int first = -1;
    if (!s_first.compare_exchange_strong(first, int(frame)) &&
        first != int(frame)) {
      const auto limit =
          std::chrono::steady_clock::now() + std::chrono::seconds(20);
      while (!s_canceled && std::chrono::steady_clock::now() < limit)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    m_input->compute(tile, frame, info);
  }
};
FX_IDENTIFIER(AfterTheCancelFx, "nexttoonzTestAfterTheCancelFx")
std::atomic<int> AfterTheCancelFx::s_first(-1);
std::atomic<bool> AfterTheCancelFx::s_canceled(false);

// under everything the scene shows
void addAfterTheCancelFx(ToonzScene &scene) {
  FxDag *dag       = scene.getXsheet()->getFxDag();
  TFxSet *terminal = dag->getTerminalFxs();
  ASSERT_EQ(terminal->getFxCount(), 1);
  TFxP shown = terminal->getFx(0);
  TFx *fx          = new AfterTheCancelFx;
  fx->getInputPort(0)->setFx(shown.getPointer());
  dag->getInternalFxs()->addFx(fx);
  terminal->removeFx(shown.getPointer());
  terminal->addFx(fx);
}

struct Cancel {
  nt::RenderJob *job = nullptr;
  std::atomic<int> reports{0};
  int ends = 0, columns = 0;
  bool done = true, canceled = false;
  int failed = 0;
  std::string file;
};

void cancelTheFirst(void *context, const nt::FrameReport &) {
  Cancel &c = *static_cast<Cancel *>(context);
  if (c.reports++ > 0) return;
  c.job->cancel();
  AfterTheCancelFx::s_canceled = true;
}

void countEnds(void *context, const nt::EndReport &report) {
  Cancel &c = *static_cast<Cancel *>(context);
  ++(report.column < 0 ? c.ends : c.columns);
  c.done &= report.done;
  c.canceled = report.canceled;
  c.failed   = report.failed;
  c.file     = report.file;
}

// the application's event loop, until the render has said that it has ended
void waitForTheEnd(const Cancel &c) {
  while (!c.ends) {
    const auto until =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(20);
    std::thread waker([&] {
      std::this_thread::sleep_until(until);
      TThread::mainThreadDispatcher()->post([] {});
    });
    TThread::mainThreadDispatcher()->waitUntil(
        [&] { return std::chrono::steady_clock::now() >= until; });
    waker.join();
  }
}

}  // namespace

// The application does not wait(): it deletes the job some time after the
// render has said that it has ended, here after a cancel.
TEST(ApplicationRender, ACanceledRenderEndsWithoutAWait) {
  std::unique_ptr<ToonzScene> scene = load("output_opaque");
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), scene.get(), nullptr));
  std::unique_ptr<nt::RenderJob> job(adopted->newRenderJob(
      (outDir("canceled") / "x.jpg").string().c_str(), nullptr));
  Cancel c;
  c.job = job.get();
  job->setWay(nt::RenderWay::application);
  job->setThreadCount(1);
  job->setFrameCallback(&cancelTheFirst, &c, nt::CallbackThread::render);
  job->setEndCallback(&countEnds, &c);
  ASSERT_TRUE(job->start().ok());
  waitForTheEnd(c);
  EXPECT_EQ(TImageWriter::getBackgroundColor(),
            Preferences::instance()->getRasterBackgroundColor());
  EXPECT_LT(c.reports, 4);
  job.reset();
  EXPECT_EQ(c.ends, 1);
  EXPECT_FALSE(c.done);
  EXPECT_TRUE(c.canceled);
  EXPECT_EQ(c.failed, 0);
}

// With several threads the other frames being computed when the cancel comes
// are reported as failed, for they are not written any more. They are no
// errors: the application says one only for what the end's report counts
// (known issue 108).
TEST(ApplicationRender, ACancelWithThreadsIsNoError) {
  std::unique_ptr<ToonzScene> scene = load("output_opaque");
  addAfterTheCancelFx(*scene);
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), scene.get(), nullptr));
  std::unique_ptr<nt::RenderJob> job(adopted->newRenderJob(
      (outDir("canceled_threads") / "x.png").string().c_str(), nullptr));
  Cancel c;
  c.job = job.get();
  job->setWay(nt::RenderWay::application);
  job->setThreadCount(4);
  job->setFrameCallback(&cancelTheFirst, &c, nt::CallbackThread::render);
  job->setEndCallback(&countEnds, &c);
  ASSERT_TRUE(job->start().ok());
  waitForTheEnd(c);
  // c.done is not how the application knows of the cancel: it is false only
  // if a thread starts another frame just then, whose computing fails.
  if (job->threadCount() > 1) EXPECT_GT(c.reports, 1);
  EXPECT_EQ(c.file.compare(0, 9, "previewed"), 0) << c.file;
  EXPECT_TRUE(c.canceled);
  EXPECT_EQ(c.failed, 0);
  EXPECT_EQ(job->framesDone(), 1);
}

// But a frame that could not be written before the cancel is one.
TEST(ApplicationRender, AFailureBeforeTheCancelIsCounted) {
  std::unique_ptr<ToonzScene> scene = load("output_opaque");
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), scene.get(), nullptr));
  const fs::path dir = outDir("canceled_unwritable");
  fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec);
  std::unique_ptr<nt::RenderJob> job(
      adopted->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  Cancel c;
  c.job = job.get();
  job->setWay(nt::RenderWay::application);
  job->setThreadCount(1);
  job->setFrameCallback(&cancelTheFirst, &c, nt::CallbackThread::render);
  job->setEndCallback(&countEnds, &c);
  ASSERT_TRUE(job->start().ok());
  waitForTheEnd(c);
  fs::permissions(dir, fs::perms::owner_all);
  EXPECT_TRUE(c.canceled);
  EXPECT_EQ(c.failed, 1);
}

// In multimedia rendering: the first column's other frames and the other
// columns are left out. From the main thread, and from a render thread.
TEST(ApplicationRender, ACanceledMultimediaRenderLeavesTheOtherColumns) {
  for (nt::CallbackThread thread :
       {nt::CallbackThread::main, nt::CallbackThread::render}) {
    std::unique_ptr<ToonzScene> scene = load("pegbar_hierarchy");
    output(*scene).setMultimediaRendering(1);
    std::unique_ptr<nt::Scene> adopted(
        nt::SceneAccess::adopt(engine(), scene.get(), nullptr));
    auto run = [&](nt::FrameFunction onFrame, Cancel &c) {
      std::unique_ptr<nt::RenderJob> job(adopted->newRenderJob(
          (outDir("canceled_columns") / "x.png").string().c_str(), nullptr));
      c.job = job.get();
      job->setWay(nt::RenderWay::application);
      job->setThreadCount(1);
      job->setFrameCallback(onFrame, &c, thread);
      job->setEndCallback(&countEnds, &c);
      EXPECT_TRUE(job->start().ok());
      EXPECT_TRUE(job->finished());
    };
    Cancel all, canceled;
    run([](void *c, const nt::FrameReport &) {
      ++static_cast<Cancel *>(c)->reports;
    }, all);
    run(&cancelTheFirst, canceled);
    EXPECT_GT(all.columns, 1);
    EXPECT_TRUE(all.done);
    // (its other frames may have been computed before the main thread got to
    // the first one's report)
    EXPECT_LE(canceled.columns, 1);
    EXPECT_FALSE(canceled.done);
    EXPECT_LT(canceled.reports, all.reports);
    EXPECT_EQ(canceled.ends, 1);
  }
}

// Frames 3 to 6, twice as long: 5 to 12, two different halves of each.
TEST(ApplicationRender, ATimeStretch) {
  const Render r = renderAs(named("stretch_to_twice")).render;
  EXPECT_EQ(framesOf(r), (std::vector<int>{4, 5, 6, 7, 8, 9, 10, 11}));
  std::set<std::string> different;
  for (const auto &p : r.pixels) different.insert(p.second.left);
  EXPECT_EQ(different.size(), 8u);
  EXPECT_EQ(r.schematic.size(), 8u);
  EXPECT_EQ(r.schematicMaximum, 7);
}

// The two eyes are not the same picture, and tcomposer's are the same as
// the application's (known issue 104: its right eye was at the left one's
// instant, half a frame earlier).
TEST(ApplicationRender, TheRightEye) {
  const Render r = renderAs(named("stereo")).render;
  ASSERT_EQ(r.pixels.size(), 4u);
  const std::string tcomposer = tcomposers("output_stereo");
  for (const auto &p : r.pixels) {
    EXPECT_NE(p.second.left, p.second.right);
    EXPECT_NE(tcomposer.find(p.second.left), std::string::npos) << p.first;
    EXPECT_NE(tcomposer.find(p.second.right), std::string::npos) << p.first;
  }
}

// A time stretch over part of the scene: tcomposer takes the frames the
// application takes (known issue 104: it took the range as frames of the
// stretched scene).
TEST(ApplicationRender, TcomposerTakesTheSameFrames) {
  const Render r = renderAs(named("stretch_to_twice")).render;
  const std::string tcomposer = tcomposers("output_stretch");
  ASSERT_FALSE(r.pixels.empty());
  std::size_t frames = 0;
  for (std::size_t at = 0; (at = tcomposer.find("sha256:", at)) !=
                           std::string::npos;
       ++at)
    ++frames;
  EXPECT_EQ(frames, r.pixels.size());
  for (const auto &p : r.pixels)
    EXPECT_NE(tcomposer.find(p.second.left), std::string::npos) << p.first;
}

// The background is (40, 80, 160) at 128 of 255.
TEST(ApplicationRender, AnOpaqueBackground) {
  const Render mp4 = renderAs(named("opaque_mp4")).render;
  const Render png = renderAs(named("translucent_png")).render;
  ASSERT_EQ(mp4.pixels.size(), 4u);
  ASSERT_EQ(png.pixels.size(), 4u);
  for (const auto &p : mp4.pixels) {
    EXPECT_EQ(p.second.corner[0], 40);
    EXPECT_EQ(p.second.corner[1], 80);
    EXPECT_EQ(p.second.corner[2], 160);
    EXPECT_EQ(p.second.corner[3], 255);
  }
  for (const auto &p : png.pixels) EXPECT_EQ(p.second.corner[3], 128);
}

// A picture format without an alpha channel gets it from the writer, whose
// background colour is the preferences' again afterwards.
TEST(ApplicationRender, AJpegOverTheScenesBackground) {
  const Case c{"jpeg", "output_opaque", "jpg", {}, true};
  const Render r = renderAs(c).render;
  // TImageWriter::save() put it into the frame itself
  EXPECT_EQ(r.pixels.begin()->second.corner[3], 255);
  int corner[4];
  application_render::fileHash(
      TFilePath(
          (fs::path(engine_test::scratch()) / "application/jpeg/x.0001.jpg")
              .wstring()),
      corner);
  EXPECT_NEAR(corner[0], 40, 6);
  EXPECT_NEAR(corner[1], 80, 6);
  EXPECT_NEAR(corner[2], 160, 6);
  EXPECT_EQ(TImageWriter::getBackgroundColor(),
            Preferences::instance()->getRasterBackgroundColor());
}

// Neither precomputing nor the fxs' cache changes a pixel.
TEST(ApplicationRender, PrecomputingAndTheCacheChangeNoPixel) {
  auto pixels = [](const char *name) {
    std::map<int, std::string> out;
    for (const auto &p : renderAs(named(name)).render.pixels)
      out[p.first] = p.second.left;
    return out;
  };
  const std::map<int, std::string> on = pixels("precompute_on");
  EXPECT_EQ(on.size(), 8u);
  EXPECT_EQ(pixels("precompute_off"), on);
  EXPECT_EQ(pixels("precompute_off_4"), on);
  EXPECT_EQ(pixels("cached_fxs"), on);
}
