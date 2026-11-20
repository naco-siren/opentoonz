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
#include <thread>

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
