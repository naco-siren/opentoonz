// TRenderer without Qt (step 10h of doc/nexttoonz_core_noqt.md): in both
// builds and in the iPad simulator, with the default main thread dispatcher
// (no TThread::init(): work posted to the main thread runs at once on the
// posting thread). A render starts in startRendering() itself, its frames are
// computed by the thread pool, and its end is told to the ports once, after
// every frame, from the thread that finished last. The build with Qt, with
// its dispatcher, is tested in tests/unit/thread/test_trenderer.cpp.
//
// The pool is shut down by the last test of test_executor.cpp, which is why
// that file comes last in the lists of tests/CMakeLists.txt.

#include <gtest/gtest.h>

#include "tdoubleparam.h"
#include "tfx.h"
#include "tfxparam.h"
#include "tmacrofx.h"
#include "tnotanimatableparam.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "trenderresourcemanager.h"
#include "tthread.h"
#include "tthreadmessage.h"

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <cmath>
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
  std::string getAlias(double frame, const TRenderSettings &) const override {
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

// Paints how far, in millionths of a pixel, the affine it is drawn with is
// moved from 0.25.
class AffineReadingFx final : public TRasterFx {
  FX_DECLARATION(AffineReadingFx)

public:
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double, const TRenderSettings &) const override {
    return "affineReadingFx";
  }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double, const TRenderSettings &info) override {
    const double moved = (info.m_affine.a13 - 0.25) * 1e6;
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32((int)std::lround(moved), 0, 0, 255));
  }
};

// Draws its source twice, with two affines 3 millionths of a pixel apart, and
// paints what each was drawn with.
class TwoPlacesFx final : public TRasterFx {
  FX_DECLARATION(TwoPlacesFx)
  TRasterFxPort m_source;

public:
  TwoPlacesFx() { addInputPort("source", m_source); }

  static TRenderSettings place(const TRenderSettings &info, int millionths) {
    TRenderSettings moved(info);
    moved.m_affine = TTranslation(0.25 + millionths * 1e-6, 0);
    return moved;
  }
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doDryCompute(TRectD &rect, double frame,
                    const TRenderSettings &info) override {
    for (int millionths : {1, 4})
      m_source->dryCompute(rect, frame, place(info, millionths));
  }
  void doCompute(TTile &tile, double frame,
                 const TRenderSettings &info) override {
    int drawnWith[2], i = 0;
    for (int millionths : {1, 4}) {
      TTile one;
      m_source->allocateAndCompute(one, tile.m_pos, tile.getRaster()->getSize(),
                                   TRasterP(), frame, place(info, millionths));
      TRaster32P ras = one.getRaster();
      drawnWith[i++] = ras->pixels(0)[0].r;
    }
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32(drawnWith[0], drawnWith[1], 0, 255));
  }
};

// Paints how far its parameter is from 0.25, in ten-thousandths.
class ParamReadingFx final : public TRasterFx {
  FX_DECLARATION(ParamReadingFx)
  TRasterFxPort m_source;  // for a macro, which needs two fxs
  TDoubleParamP m_value;

public:
  ParamReadingFx() : m_value(0.25) {
    addInputPort("source", m_source);
    bindParam(this, "value", m_value);
  }
  TDoubleParamP value() const { return m_value; }
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    const double tenThousandths = (m_value->getValue(frame) - 0.25) * 1e4;
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32((int)std::lround(tenThousandths), 0, 0, 255));
  }
};

// Paints how far its parameter, which is not animatable, is from 0.25, in
// ten-millionths.
class NAParamReadingFx final : public TRasterFx {
  FX_DECLARATION(NAParamReadingFx)
  TNADoubleParamP m_value;

public:
  NAParamReadingFx() : m_value(0.25) { bindParam(this, "value", m_value); }
  void setValue(double value) { m_value->setValue(value); }
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double, const TRenderSettings &) override {
    const double tenMillionths = (m_value->getValue() - 0.25) * 1e7;
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32((int)std::lround(tenMillionths), 0, 0, 255));
  }
};

// Paints how far the colour space gamma it is drawn with is from 2.2, in
// ten-millionths.
class GammaReadingFx final : public TRasterFx {
  FX_DECLARATION(GammaReadingFx)

public:
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double, const TRenderSettings &info) override {
    const double tenMillionths = (info.m_colorSpaceGamma - 2.2) * 1e7;
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32((int)std::lround(tenMillionths), 0, 0, 255));
  }
};

// Draws its two sources, the second with a colour space gamma moved by
// gammaMove, and paints the red of each.
class TwoSourcesFx final : public TRasterFx {
  FX_DECLARATION(TwoSourcesFx)
  TRasterFxPort m_a, m_b;

public:
  static double s_gammaMove;

  TwoSourcesFx() {
    addInputPort("a", m_a);
    addInputPort("b", m_b);
  }
  static TRenderSettings second(const TRenderSettings &info) {
    TRenderSettings moved(info);
    moved.m_colorSpaceGamma += s_gammaMove;
    return moved;
  }
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-100, -100, 100, 100);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  void doDryCompute(TRectD &rect, double frame,
                    const TRenderSettings &info) override {
    m_a->dryCompute(rect, frame, info);
    m_b->dryCompute(rect, frame, second(info));
  }
  void doCompute(TTile &tile, double frame,
                 const TRenderSettings &info) override {
    int red[2], i = 0;
    for (TRasterFxPort *port : {&m_a, &m_b}) {
      TTile one;
      (*port)->allocateAndCompute(one, tile.m_pos, tile.getRaster()->getSize(),
                                  TRasterP(), frame,
                                  port == &m_a ? info : second(info));
      TRaster32P ras = one.getRaster();
      red[i++]       = ras->pixels(0)[0].r;
    }
    if (TRaster32P ras = tile.getRaster())
      ras->fill(TPixel32(red[0], red[1], 0, 255));
  }
};
double TwoSourcesFx::s_gammaMove = 0;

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

bool waitForFinished(CountingPort &port, int renders = 1) {
  for (int i = 0; i < 10000 && port.m_finished < renders; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  return port.m_finished >= renders;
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

// Is told of the end of each render after the ports are, as the managers of
// the caches are, and can take its time over it.
class SlowEndManager final : public TRenderResourceManager {
public:
  static TRenderResourceManagerGenerator *gen();
  static TRenderResourceManagerGenerator *deps();
  static std::atomic<int> s_pause;  // milliseconds
  static std::atomic<int> s_ended;

  void onRenderInstanceEnd(unsigned long) override {
    if (!s_pause) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(s_pause));
    ++s_ended;
  }
};
std::atomic<int> SlowEndManager::s_pause(0), SlowEndManager::s_ended(0);

class SlowEndManagerGenerator final : public TRenderResourceManagerGenerator {
public:
  TRenderResourceManager *operator()() override { return new SlowEndManager; }
};

struct SlowEnds {
  SlowEnds() {
    SlowEndManager::s_ended = 0;
    SlowEndManager::s_pause = 100;
  }
  ~SlowEnds() { SlowEndManager::s_pause = 0; }
};

}  // namespace

MANAGER_FILESCOPE_DECLARATION(SlowEndManager, SlowEndManagerGenerator)

FX_IDENTIFIER(NoQtFrameFx, "nexttoonzTestNoQtFrameFx")
FX_IDENTIFIER(AffineReadingFx, "nexttoonzTestAffineReadingFx")
FX_IDENTIFIER(TwoPlacesFx, "nexttoonzTestTwoPlacesFx")
FX_IDENTIFIER(ParamReadingFx, "nexttoonzTestParamReadingFx")
FX_IDENTIFIER(NAParamReadingFx, "nexttoonzTestNAParamReadingFx")
FX_IDENTIFIER(GammaReadingFx, "nexttoonzTestGammaReadingFx")
FX_IDENTIFIER(TwoSourcesFx, "nexttoonzTestTwoSourcesFx")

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

// Known issue 190: the ports are told of the end of a render before its last
// task is over with it. Whoever was told may destroy the renderer and leave
// the program, so the renderer waits.
TEST(RendererWithoutQt, ItsDestructorWaitsForTheEndOfTheRender) {
  TThread::Executor::init();
  SlowEnds slow;
  TRasterFxP fx = new NoQtFrameFx;
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  {
    TRenderer renderer(3);
    renderer.addPort(&port);
    renderer.startRendering(frames(fx, 5));
    ASSERT_TRUE(waitForFinished(port));
    EXPECT_EQ(SlowEndManager::s_ended.load(), 0);
    renderer.removePort(&port);
  }
  EXPECT_EQ(SlowEndManager::s_ended.load(), 1);
}

TEST(RendererWithoutQt, StopRenderingWaitsForTheEndOfTheRender) {
  TThread::Executor::init();
  SlowEnds slow;
  TRasterFxP fx = new NoQtFrameFx;
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  TRenderer renderer(3);
  renderer.addPort(&port);
  // in the middle of the end
  renderer.startRendering(frames(fx, 5));
  ASSERT_TRUE(waitForFinished(port));
  renderer.stopRendering(true);
  EXPECT_EQ(SlowEndManager::s_ended.load(), 1);
  // before it
  renderer.startRendering(frames(fx, 5));
  renderer.stopRendering(true);
  EXPECT_EQ(SlowEndManager::s_ended.load(), 2);
  renderer.removePort(&port);
}

// Nothing of the render is left to the render threads: not the fx either.
TEST(RendererWithoutQt, NothingIsHeldOnceTheRendererIsGone) {
  TThread::Executor::init();
  TRasterFxP fx = new NoQtFrameFx;
  int held      = 0;
  for (int i = 0; i < 300; ++i) {
    CountingPort port;
    port.setRenderArea(TRectD(-4, -4, 4, 4));
    {
      TRenderer renderer(3);
      renderer.addPort(&port);
      renderer.startRendering(frames(fx, 3));
      while (!port.m_finished) std::this_thread::yield();
      renderer.removePort(&port);
    }
    held += fx->getRefCount() != 1;
  }
  EXPECT_EQ(held, 0);
}

// The end of a render may be what destroys the renderer (MovieRenderer), and
// must not wait for itself.
TEST(RendererWithoutQt, AnEndMayDestroyItsRenderer) {
  class Port final : public TRenderPort {
  public:
    std::unique_ptr<TRenderer> m_renderer;
    std::atomic<bool> m_destroyed{false};
    void onRenderRasterCompleted(const RenderData &) override {}
    void onRenderFailure(const RenderData &, TException &) override {}
    void onRenderFinished(bool) override {
      m_renderer.reset();
      m_destroyed = true;
    }
  } port;
  TThread::Executor::init();
  SlowEnds slow;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  port.m_renderer = std::make_unique<TRenderer>(2);
  TRenderer other(*port.m_renderer);
  other.addPort(&port);
  other.startRendering(frames(new NoQtFrameFx, 3));
  for (int i = 0; i < 1000 && !port.m_destroyed; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  ASSERT_TRUE(port.m_destroyed);
  other.stopRendering(true);
  EXPECT_EQ(SlowEndManager::s_ended.load(), 1);
  other.removePort(&port);
}

// Known issue 191: the managers of every render are kept in one table, by the
// id of the render. The render threads look theirs up at each frame while
// another render, of this renderer or another, is entered or taken out.
TEST(RendererWithoutQt, ARenderStartsAndEndsWhileAnotherIsDrawn) {
  TThread::Executor::init();
  TRasterFxP fx = new NoQtFrameFx;
  CountingPort drawn, started;
  drawn.setRenderArea(TRectD(-4, -4, 4, 4));
  started.setRenderArea(TRectD(-4, -4, 4, 4));
  TRenderer drawing(3), starting(1);
  drawing.addPort(&drawn);
  starting.addPort(&started);
  const int renders = 20;
  for (int i = 0; i < renders; ++i) {
    drawing.startRendering(frames(fx, 25));
    for (int j = 0; j < 5; ++j) starting.startRendering(frames(fx, 1));
  }
  EXPECT_TRUE(waitForFinished(drawn, renders));
  EXPECT_TRUE(waitForFinished(started, 5 * renders));
  EXPECT_EQ(drawn.m_failed + started.m_failed, 0);
  drawing.removePort(&drawn);
  starting.removePort(&started);
}

// Two renders with the same effect share its results by their names. Known
// issue 192: one took a result from the pool while the other deleted it.
// Known issue 193: each could make an image cache of its own.
TEST(RendererWithoutQt, TwoThreadsRenderAtTheSameTime) {
  TThread::Executor::init();
  const int renders = 100;
  std::vector<unsigned long> ids[2];
  int completed[2] = {0, 0};
  auto render      = [&](int who) {
    TRasterFxP fx = new NoQtFrameFx;
    for (int i = 0; i < renders; ++i) {
      CountingPort port;
      port.setRenderArea(TRectD(-4, -4, 4, 4));
      TRenderer renderer(2);
      renderer.addPort(&port);
      ids[who].push_back(renderer.startRendering(frames(fx, 3)));
      waitForFinished(port);
      renderer.stopRendering(true);  // the end of it, too
      completed[who] += int(port.m_completed.size());
      renderer.removePort(&port);
    }
  };
  std::thread other(render, 1);
  render(0);
  other.join();
  EXPECT_EQ(completed[0], 3 * renders);
  EXPECT_EQ(completed[1], 3 * renders);
  std::set<unsigned long> different(ids[0].begin(), ids[0].end());
  different.insert(ids[1].begin(), ids[1].end());
  EXPECT_EQ(different.size(), 2u * renders);
}

// Known issue 149: a result is shared by its alias, which had the affine
// rounded to 5 decimals, so the first of two affines that near was what both
// were drawn with; with several render threads, whichever came first.
TEST(RendererWithoutQt, EveryAffineIsDrawnWithItself) {
  TThread::Executor::init();
  TRasterFxP fx = new TwoPlacesFx;
  ASSERT_TRUE(fx->connect("source", new AffineReadingFx));
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  {
    TRenderer renderer(1);
    renderer.addPort(&port);
    renderer.startRendering(frames(fx, 1));
    ASSERT_TRUE(waitForFinished(port));
    renderer.removePort(&port);
  }
  std::lock_guard<std::mutex> lock(port.m_mutex);
  ASSERT_EQ(port.m_completed.size(), 1u);
  EXPECT_EQ(port.m_completed[0], TPixel32(1, 4, 0, 255));
}

TEST(RendererWithoutQt, AnAffineAliasTellsAffinesApart) {
  const std::string at1 = TRasterFx::affineAlias(TTranslation(1, 0));
  EXPECT_EQ(at1, "1,0,1,0,1,0");
  EXPECT_EQ(TRasterFx::affineAlias(TTranslation(1, -0.0)), at1);
  EXPECT_NE(TRasterFx::affineAlias(TTranslation(std::nextafter(1.0, 2.0), 0)),
            at1);
  EXPECT_NE(TRasterFx::affineAlias(TTranslation(1, 7e-15)), at1);
}

namespace {

// Renders the frames of fx with one thread; the pixel of each frame.
std::map<int, TPixel32> renderOnOneThread(const TRasterFxP &fx, int count) {
  TThread::Executor::init();
  CountingPort port;
  port.setRenderArea(TRectD(-4, -4, 4, 4));
  {
    TRenderer renderer(1);
    renderer.addPort(&port);
    renderer.startRendering(frames(fx, count));
    EXPECT_TRUE(waitForFinished(port));
    renderer.removePort(&port);
  }
  std::lock_guard<std::mutex> lock(port.m_mutex);
  return port.m_completed;
}

}  // namespace

// Known issue 150: the alias of a parameter had its value with 3 decimals
// (a macro's, 2), and the renderer draws a frame once for all frames of the
// same alias; so a frame whose value was that near another's was given the
// other frame's picture, with one thread too.
TEST(RendererWithoutQt, EveryFrameIsDrawnWithItsOwnParameterValue) {
  ParamReadingFx *reading = new ParamReadingFx;
  reading->value()->setValue(0, 0.25);
  reading->value()->setValue(1, 0.2501);
  std::map<int, TPixel32> drawn = renderOnOneThread(reading, 2);
  ASSERT_EQ(drawn.size(), 2u);
  EXPECT_EQ(drawn[0], TPixel32(0, 0, 0, 255));
  EXPECT_EQ(drawn[1], TPixel32(1, 0, 0, 255));
}

TEST(RendererWithoutQt, EveryFrameOfAMacroIsDrawnWithItsOwnParameterValue) {
  ParamReadingFx *reading = new ParamReadingFx;
  reading->value()->setValue(0, 0.25);
  reading->value()->setValue(1, 0.2501);
  TFxP source(new AffineReadingFx);
  ASSERT_TRUE(reading->connect("source", source.getPointer()));
  TRasterFxP macro = TMacroFx::create({source, TFxP(reading)});
  ASSERT_TRUE(macro);
  std::map<int, TPixel32> drawn = renderOnOneThread(macro, 2);
  ASSERT_EQ(drawn.size(), 2u);
  EXPECT_EQ(drawn[0], TPixel32(0, 0, 0, 255));
  EXPECT_EQ(drawn[1], TPixel32(1, 0, 0, 255));
}

// A parameter that is not animatable had 6 decimals.
TEST(RendererWithoutQt, TwoNearValuesOfAParameterAreDrawnApart) {
  TwoSourcesFx::s_gammaMove = 0;
  NAParamReadingFx *a = new NAParamReadingFx, *b = new NAParamReadingFx;
  b->setValue(0.2500001);
  TRasterFxP fx = new TwoSourcesFx;
  ASSERT_TRUE(fx->connect("a", a));
  ASSERT_TRUE(fx->connect("b", b));
  std::map<int, TPixel32> drawn = renderOnOneThread(fx, 1);
  ASSERT_EQ(drawn.size(), 1u);
  EXPECT_EQ(drawn[0], TPixel32(0, 1, 0, 255));
}

// So had the colour space gamma.
TEST(RendererWithoutQt, TwoNearGammasAreDrawnApart) {
  TwoSourcesFx::s_gammaMove = 1e-7;
  TRasterFxP gamma          = new GammaReadingFx;
  TRasterFxP fx             = new TwoSourcesFx;
  ASSERT_TRUE(fx->connect("a", gamma.getPointer()));
  ASSERT_TRUE(fx->connect("b", gamma.getPointer()));
  std::map<int, TPixel32> drawn = renderOnOneThread(fx, 1);
  TwoSourcesFx::s_gammaMove     = 0;
  ASSERT_EQ(drawn.size(), 1u);
  EXPECT_EQ(drawn[0], TPixel32(0, 1, 0, 255));
}
