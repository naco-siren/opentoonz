// TRenderer with the main thread dispatcher of the Qt build (step 10b of
// doc/nexttoonz_core_noqt.md): a render starts later, on the main thread,
// through the dispatcher; stopRendering(true) waits through it until every
// task has finished; the precomputing runs, which process the pending events
// between tasks, still render every frame. main() makes the QCoreApplication
// and installs the dispatcher (TThread::init()).

#include <gtest/gtest.h>

#include "tfx.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "tthreadmessage.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <functional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

// Fills its tile with a colour that tells the frame: red = 10 * frame.
class FrameColourFx final : public TRasterFx {
  FX_DECLARATION(FrameColourFx)

public:
  static std::atomic<int> s_computing;  // doCompute() calls under way
  static std::atomic<int> s_delayMs;    // how long each one takes

  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TConsts::infiniteRectD;
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  // one render task per frame, not one for all the frames
  std::string getAlias(double frame,
                       const TRenderSettings &) const override {
    return "frameColourFx" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }

  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    ++s_computing;
    std::this_thread::sleep_for(std::chrono::milliseconds(s_delayMs.load()));
    TRaster32P ras = tile.getRaster();
    if (ras) ras->fill(TPixel32((int)(10 * frame), 0, 0, 255));
    --s_computing;
  }
};

std::atomic<int> FrameColourFx::s_computing(0);
std::atomic<int> FrameColourFx::s_delayMs(0);

// Records what the renderer tells its ports. Raster notifications come from
// the render threads, the end of the render on the main thread.
class RecordingPort final : public TRenderPort {
public:
  std::mutex m_mutex;
  std::map<double, TPixel32> m_completed;  // frame -> its first pixel
  std::atomic<int> m_started{0};
  bool m_finished = false, m_canceled = false;

  void onRenderRasterStarted(const RenderData &) override { ++m_started; }
  void onRenderRasterCompleted(const RenderData &rd) override {
    TRaster32P ras = rd.m_rasA;
    std::lock_guard<std::mutex> lock(m_mutex);
    for (double f : rd.m_frames)
      m_completed[f] = ras ? ras->pixels(0)[0] : TPixel32();
  }
  void onRenderFinished(bool isCanceled) override {
    m_finished = true;
    m_canceled = isCanceled;
  }
};

// The main thread's events are processed until done() holds, for at most
// ten seconds (a hung render fails the test instead of hanging it).
bool waitFor(const std::function<bool()> &done) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  bool timedOut = false;
  // something must wake the wait now and then to check the deadline
  std::atomic<bool> stop(false);
  std::thread waker([&stop] {
    while (!stop) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      TThread::mainThreadDispatcher()->post([] {});
    }
  });
  TThread::mainThreadDispatcher()->waitUntil([&] {
    if (done()) return true;
    timedOut = std::chrono::steady_clock::now() > deadline;
    return timedOut;
  });
  stop = true;
  waker.join();
  return !timedOut;
}

class TRendererThreads : public ::testing::Test {
protected:
  TRasterFxP m_fx;
  TRenderSettings m_info;
  RecordingPort m_port;

  void SetUp() override {
    m_fx = new FrameColourFx;
    FrameColourFx::s_delayMs = 0;
    m_info.m_bpp = 32;
    m_port.setRenderArea(TRectD(-8, -8, 8, 8));
  }

  std::vector<TRenderer::RenderData> *frames(int count) {
    auto *rds = new std::vector<TRenderer::RenderData>;
    TFxPair pair;
    pair.m_frameA = m_fx;
    for (int f = 0; f < count; ++f)
      rds->push_back(TRenderer::RenderData(f, m_info, pair));
    return rds;
  }

  void expectEveryFrame(int count) {
    std::lock_guard<std::mutex> lock(m_port.m_mutex);
    ASSERT_EQ((int)m_port.m_completed.size(), count);
    for (int f = 0; f < count; ++f)
      EXPECT_EQ(m_port.m_completed[f], TPixel32(10 * f, 0, 0, 255))
          << "frame " << f;
  }
};

}  // namespace

FX_IDENTIFIER(FrameColourFx, "nexttoonzTestFrameColourFx")

// Started on the main thread, the render does not begin inside the call:
// it is posted, as the queued signal it replaces was.
TEST_F(TRendererThreads, AStartFromTheMainThreadIsPostedNotRun) {
  TRenderer renderer(2);
  renderer.addPort(&m_port);

  ASSERT_TRUE(TThread::isMainThread());
  renderer.startRendering(frames(4));
  EXPECT_EQ(m_port.m_started.load(), 0);
  EXPECT_FALSE(m_port.m_finished);

  ASSERT_TRUE(waitFor([this] { return m_port.m_finished; }));
  EXPECT_FALSE(m_port.m_canceled);
  expectEveryFrame(4);
  renderer.removePort(&m_port);
}

// The precomputing runs process the pending events between tasks.
TEST_F(TRendererThreads, WithPrecomputingEveryFrameIsRendered) {
  TRenderer renderer(4);
  renderer.enablePrecomputing(true);
  renderer.addPort(&m_port);

  renderer.startRendering(frames(6));
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished; }));
  expectEveryFrame(6);
  renderer.removePort(&m_port);
}

// stopRendering(true) returns only when no task is running any more, and
// the end of the render has been told to the ports by then.
TEST_F(TRendererThreads, StopRenderingWaitsForTheTasks) {
  FrameColourFx::s_delayMs = 100;
  TRenderer renderer(2);
  renderer.addPort(&m_port);

  renderer.startRendering(frames(8));
  ASSERT_TRUE(waitFor([] { return FrameColourFx::s_computing > 0; }));

  renderer.stopRendering(true);
  EXPECT_EQ(FrameColourFx::s_computing.load(), 0);
  EXPECT_TRUE(m_port.m_finished);
  renderer.removePort(&m_port);
}

//=============================================================================
// Where and when a render's notifications arrive (step 10h of
// doc/nexttoonz_core_noqt.md). Written against the render tasks as
// QtRunnables, whose finished and exception signals reached the task's
// onFinished() through a queued connection on the main thread; they must
// pass unchanged once the tasks post onFinished() through the main thread
// dispatcher.

namespace {

// Frames: what the fx does for each.
struct Script {
  std::atomic<int> failFrame{-1};    // throws a TException on this frame
  std::atomic<bool> postMarkers{false};  // posts a marker to the main thread
  std::atomic<int> delayMs{0};
};
Script g_script;

class ScriptedFx final : public TRasterFx {
  FX_DECLARATION(ScriptedFx)

public:
  static std::mutex s_mutex;
  static std::vector<std::string> s_events;  // in the order they happen

  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TConsts::infiniteRectD;
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double frame,
                       const TRenderSettings &) const override {
    return "scriptedFx" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }

  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    std::this_thread::sleep_for(
        std::chrono::milliseconds(g_script.delayMs.load()));
    if ((int)frame == g_script.failFrame) throw TException(L"scripted failure");
    if (g_script.postMarkers) {
      int f = (int)frame;
      TThread::mainThreadDispatcher()->post([f] {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_events.push_back("marker " + std::to_string(f));
      });
    }
    TRaster32P ras = tile.getRaster();
    if (ras) ras->fill(TPixel32((int)(10 * frame), 0, 0, 255));
  }
};
std::mutex ScriptedFx::s_mutex;
std::vector<std::string> ScriptedFx::s_events;

void record(const std::string &event) {
  std::lock_guard<std::mutex> lock(ScriptedFx::s_mutex);
  ScriptedFx::s_events.push_back(event);
}

// Each notification with the thread it came on.
class ThreadRecordingPort final : public TRenderPort {
public:
  bool m_throwOnFailure = false;
  std::atomic<bool> m_finished{false};
  bool m_canceled = false;

  static std::string where() { return TThread::isMainThread() ? "main" : "worker"; }

  void onRenderRasterStarted(const RenderData &rd) override {
    record("started " + std::to_string((int)rd.m_frames[0]) + " " + where());
  }
  void onRenderRasterCompleted(const RenderData &rd) override {
    record("completed " + std::to_string((int)rd.m_frames[0]) + " " +
           where());
  }
  void onRenderFailure(const RenderData &rd, TException &) override {
    record("failed " + std::to_string((int)rd.m_frames[0]) + " " + where());
    if (m_throwOnFailure) throw std::runtime_error("port failure");
  }
  void onRenderFinished(bool isCanceled) override {
    record(std::string("finished ") + (isCanceled ? "canceled " : "") +
           where());
    m_canceled = isCanceled;
    m_finished = true;
  }
};

class TRendererNotifications : public ::testing::Test {
protected:
  TRasterFxP m_fx;
  TRenderSettings m_info;
  ThreadRecordingPort m_port;

  void SetUp() override {
    m_fx = new ScriptedFx;
    g_script.failFrame   = -1;
    g_script.postMarkers = false;
    g_script.delayMs     = 0;
    std::lock_guard<std::mutex> lock(ScriptedFx::s_mutex);
    ScriptedFx::s_events.clear();
    m_info.m_bpp = 32;
    m_port.setRenderArea(TRectD(-8, -8, 8, 8));
  }

  unsigned long start(TRenderer &renderer, int count) {
    auto *rds = new std::vector<TRenderer::RenderData>;
    TFxPair pair;
    pair.m_frameA = m_fx;
    for (int f = 0; f < count; ++f)
      rds->push_back(TRenderer::RenderData(f, m_info, pair));
    return renderer.startRendering(rds);
  }

  std::vector<std::string> events() {
    std::lock_guard<std::mutex> lock(ScriptedFx::s_mutex);
    return ScriptedFx::s_events;
  }

  int count(const std::string &prefix) {
    int n = 0;
    for (const std::string &e : events())
      if (e.compare(0, prefix.size(), prefix) == 0) ++n;
    return n;
  }
};

}  // namespace

FX_IDENTIFIER(ScriptedFx, "nexttoonzTestScriptedFx")

// The rasters are told about on the render threads, the end of the render
// once, on the main thread, after every raster.
TEST_F(TRendererNotifications, RastersOnWorkersTheEndOnceOnTheMainThread) {
  TRenderer renderer(3);
  renderer.addPort(&m_port);
  start(renderer, 6);
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished.load(); }));
  std::vector<std::string> ev = events();
  EXPECT_EQ(count("started"), 6);
  EXPECT_EQ(count("completed"), 6);
  EXPECT_EQ(count("started 0 worker"), 1);
  EXPECT_EQ(count("completed 5 worker"), 1);
  EXPECT_EQ(count("finished main"), 1);
  EXPECT_EQ(count("finished"), 1);
  EXPECT_EQ(ev.back(), "finished main");
  renderer.removePort(&m_port);
}

// What a task posts to the main thread while it runs arrives before the end
// of the render: the end comes through the same queue, after the tasks.
TEST_F(TRendererNotifications, WorkPostedByTheTasksArrivesBeforeTheEnd) {
  g_script.postMarkers = true;
  TRenderer renderer(4);
  renderer.addPort(&m_port);
  start(renderer, 8);
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished.load(); }));
  std::vector<std::string> ev = events();
  EXPECT_EQ(count("marker"), 8);
  EXPECT_EQ(ev.back(), "finished main");
  renderer.removePort(&m_port);
}

// A frame whose fx throws is told about as a failure, on its render thread;
// the render still ends, on the main thread.
TEST_F(TRendererNotifications, AFailingFrameStillEndsTheRender) {
  g_script.failFrame = 2;
  TRenderer renderer(2);
  renderer.addPort(&m_port);
  start(renderer, 4);
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished.load(); }));
  EXPECT_EQ(count("failed 2 worker"), 1);
  EXPECT_EQ(count("completed"), 3);
  EXPECT_EQ(count("finished main"), 1);
  EXPECT_FALSE(m_port.m_canceled);
  renderer.removePort(&m_port);
}

// An exception that escapes the task (here, from the port's own failure
// notification) takes the pool's exception path: the end still arrives, once,
// on the main thread.
TEST_F(TRendererNotifications, AnEscapingExceptionStillEndsTheRender) {
  g_script.failFrame       = 1;
  m_port.m_throwOnFailure = true;
  TRenderer renderer(2);
  renderer.addPort(&m_port);
  start(renderer, 3);
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished.load(); }));
  EXPECT_EQ(count("failed 1 worker"), 1);
  EXPECT_EQ(count("finished main"), 1);
  EXPECT_EQ(count("finished"), 1);
  renderer.removePort(&m_port);
}

// Aborting a render: the tasks that have not run yet fail at once, on their
// render threads, and the end arrives once on the main thread, as canceled
// (known issue 53: TRendererImp::notifyRenderFinished() called
// onRenderFinished() without the flag it was given, always false).
TEST_F(TRendererNotifications, AnAbortedRenderEndsCanceled) {
  g_script.delayMs = 60;
  TRenderer renderer(1);
  renderer.addPort(&m_port);
  unsigned long id = start(renderer, 6);
  ASSERT_TRUE(waitFor([this] { return count("started") > 0; }));
  renderer.abortRendering(id);
  ASSERT_TRUE(waitFor([this] { return m_port.m_finished.load(); }));
  EXPECT_EQ(count("finished canceled main"), 1);
  EXPECT_EQ(count("finished"), 1);
  EXPECT_TRUE(m_port.m_canceled);
  EXPECT_GT(count("failed"), 0);
  for (const std::string &e : events())
    if (e.compare(0, 6, "failed") == 0)
      EXPECT_NE(e.find("worker"), std::string::npos) << e;
  renderer.removePort(&m_port);
}
