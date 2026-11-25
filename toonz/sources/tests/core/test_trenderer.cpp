// TRenderer without Qt (step 10h of doc/nexttoonz_core_noqt.md): in both
// builds and in the iPad simulator, with the default main thread dispatcher
// (no TThread::init(): work posted to the main thread runs at once on the
// posting thread). A render starts in startRendering() itself, its frames are
// computed by the thread pool, and its end is told to the ports once, after
// every frame, from the thread that finished last. The build with Qt, with
// its dispatcher, is tested in tests/thread/test_trenderer.cpp.
//
// The pool is shut down by the last test of test_executor.cpp, which is why
// that file comes last in the lists of tests/CMakeLists.txt.

#include <gtest/gtest.h>

#include "tfx.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "tthread.h"
#include "tthreadmessage.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace {

class NoQtFrameFx final : public TRasterFx {
  FX_DECLARATION(NoQtFrameFx)

public:
  static std::atomic<int> s_failFrame;

  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TConsts::infiniteRectD;
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double frame,
                       const TRenderSettings &) const override {
    return "noQtFrameFx" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    if ((int)frame == s_failFrame) throw TException(L"failure");
    TRaster32P ras = tile.getRaster();
    if (ras) ras->fill(TPixel32((int)(10 * frame), 0, 0, 255));
  }
};
std::atomic<int> NoQtFrameFx::s_failFrame(-1);

class CountingPort final : public TRenderPort {
public:
  std::mutex m_mutex;
  std::map<int, TPixel32> m_completed;
  std::atomic<int> m_failed{0}, m_finished{0};
  std::atomic<int> m_completedWhenFinished{-1};

  void onRenderRasterCompleted(const RenderData &rd) override {
    TRaster32P ras = rd.m_rasA;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_completed[(int)rd.m_frames[0]] = ras ? ras->pixels(0)[0] : TPixel32();
  }
  void onRenderFailure(const RenderData &, TException &) override {
    ++m_failed;
  }
  void onRenderFinished(bool) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_completedWhenFinished = int(m_completed.size()) + m_failed;
    ++m_finished;
  }
};

bool waitForFinished(CountingPort &port) {
  for (int i = 0; i < 1000 && port.m_finished == 0; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  return port.m_finished > 0;
}

std::vector<TRenderer::RenderData> *frames(const TRasterFxP &fx, int count) {
  TRenderSettings info;
  info.m_bpp = 32;
  TFxPair pair;
  pair.m_frameA = fx;
  auto *rds     = new std::vector<TRenderer::RenderData>;
  for (int f = 0; f < count; ++f)
    rds->push_back(TRenderer::RenderData(f, info, pair));
  return rds;
}

}  // namespace

FX_IDENTIFIER(NoQtFrameFx, "nexttoonzTestNoQtFrameFx")

TEST(RendererWithoutQt, RendersEveryFrameAndEndsOnce) {
  TThread::Executor::init();  // as the core test programs do
  NoQtFrameFx::s_failFrame = -1;
  TRasterFxP fx            = new NoQtFrameFx;
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  {
    TRenderer renderer(3);
    renderer.addPort(&port);
    renderer.startRendering(frames(fx, 5));
    ASSERT_TRUE(waitForFinished(port));
    renderer.removePort(&port);
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  EXPECT_EQ(port.m_finished.load(), 1);
  EXPECT_EQ(port.m_completedWhenFinished.load(), 5);
  std::lock_guard<std::mutex> lock(port.m_mutex);
  ASSERT_EQ(port.m_completed.size(), 5u);
  for (int f = 0; f < 5; ++f)
    EXPECT_EQ(port.m_completed[f], TPixel32(10 * f, 0, 0, 255)) << f;
}

TEST(RendererWithoutQt, AFailingFrameStillEndsTheRender) {
  TThread::Executor::init();
  NoQtFrameFx::s_failFrame = 1;
  TRasterFxP fx            = new NoQtFrameFx;
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  {
    TRenderer renderer(2);
    renderer.addPort(&port);
    renderer.startRendering(frames(fx, 3));
    ASSERT_TRUE(waitForFinished(port));
    renderer.removePort(&port);
  }
  EXPECT_EQ(port.m_failed.load(), 1);
  EXPECT_EQ(port.m_finished.load(), 1);
  NoQtFrameFx::s_failFrame = -1;
}

// stopRendering(true) with the default dispatcher: its wait wakes when the
// last task's end runs (on that task's thread) and returns.
TEST(RendererWithoutQt, StopRenderingWaits) {
  TThread::Executor::init();
  TRasterFxP fx = new NoQtFrameFx;
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  TRenderer renderer(2);
  renderer.addPort(&port);
  renderer.startRendering(frames(fx, 6));
  renderer.stopRendering(true);
  EXPECT_EQ(port.m_finished.load(), 1);
  renderer.removePort(&port);
}
