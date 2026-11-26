// MovieRenderer's end, before step 11 of doc/nexttoonz_core_noqt.md changes
// it (step 11a: characterization, written against the code as it is), on
// the Qt main thread dispatcher as in tcomposer.
//
// tcomposer renders through MovieRenderer and leaves its event loop only in
// its listener's onSequenceCompleted(). These tests pin when that call
// comes: after a render whose frames all succeed, and NOT after a render in
// which a frame failed to compute (onRenderFailure sets m_failure, and
// onRenderFinished then skips the listeners). So tcomposer, given a frame
// that fails, would wait forever (section 9.1; step 11c is to end such a
// render with a non-zero exit code instead, and changes the second test).
//
// This program does not load stdfx: every render start of a program that
// does creates a QOffscreenSurface for the shader fxs (SCMDelegate), which
// needs a QGuiApplication (tcomposer has a QApplication).

#include <gtest/gtest.h>

#include "tfx.h"
#include "tiio_std.h"
#include "tnzimage.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "tsystem.h"
#include "tthread.h"
#include "tthreadmessage.h"

#include "toonz/movierenderer.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toutputproperties.h"
#include "tenv.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

namespace {

class MovieFrameFx final : public TRasterFx {
  FX_DECLARATION(MovieFrameFx)

public:
  static std::atomic<int> s_failFrame;

  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TConsts::infiniteRectD;
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double frame,
                       const TRenderSettings &) const override {
    return "movieFrameFx" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    if ((int)frame == s_failFrame) throw TException(L"scripted failure");
    TRaster32P ras = tile.getRaster();
    if (ras) ras->fill(TPixel32((int)(20 * frame), 0, 0, 255));
  }
};
std::atomic<int> MovieFrameFx::s_failFrame(-1);

class RecordingListener final : public MovieRenderer::Listener {
public:
  std::atomic<int> m_completed{0}, m_failed{0}, m_sequenceCompleted{0};
  bool onFrameCompleted(int) override {
    ++m_completed;
    return true;
  }
  bool onFrameFailed(int, TException &) override {
    ++m_failed;
    return true;
  }
  void onSequenceCompleted(const TFilePath &) override {
    ++m_sequenceCompleted;
  }
};

// Tells when TRenderer's render has really ended: its ports are told after
// every frame, on the main thread (MovieRenderer's own port is one of them).
class EndPort final : public TRenderPort {
public:
  std::atomic<int> m_finished{0};
  void onRenderFinished(bool) override { ++m_finished; }
};

// The main thread's events for the given time, or until done() holds.
void processEventsUntil(const std::function<bool()> &done,
                        std::chrono::milliseconds limit) {
  const auto deadline = std::chrono::steady_clock::now() + limit;
  std::atomic<bool> stop(false);
  std::thread waker([&stop] {
    while (!stop) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      TThread::mainThreadDispatcher()->post([] {});
    }
  });
  TThread::mainThreadDispatcher()->waitUntil([&] {
    return done() || std::chrono::steady_clock::now() > deadline;
  });
  stop = true;
  waker.join();
}

struct Outcome {
  int completed, failed, sequenceCompleted, rendererFinished, files;
};

// MovieRenderer reads the Preferences, which need a stuff directory (its
// rooms); a scratch copy, since the Preferences may write to it.
void setUpStuffOnce() {
  static bool done = [] {
    namespace fs = std::filesystem;
    fs::path src(NEXTTOONZ_STUFF_DIR);
    // one per process: ctest runs each test in a process of its own, and
    // in parallel
    fs::path dst = fs::temp_directory_path() /
                   ("nexttoonz_thread_tests_stuff_" +
                    std::to_string(TSystem::getProcessId()));
    fs::remove_all(dst);
    fs::create_directories(dst);
    for (const auto &entry : fs::directory_iterator(src)) {
      std::string name = entry.path().filename().string();
      if (name == "doc" || name == "library") continue;
      fs::copy(entry.path(), dst / name,
               fs::copy_options::recursive | fs::copy_options::copy_symlinks);
    }
    TEnv::setRootVarName("TOONZROOT");
    TEnv::setSystemVarPrefix("TOONZ");
    TEnv::setStuffDir(TFilePath(dst.wstring()));
    // removed when the process ends
    static struct Remover {
      fs::path m_dir;
      ~Remover() {
        std::error_code ec;
        fs::remove_all(m_dir, ec);
      }
    } remover{dst};
    Tiio::defineStd();
    initImageIo();
    return true;
  }();
  (void)done;
}

Outcome renderThreeFrames(const std::string &name, int failFrame) {
  setUpStuffOnce();
  TThread::Executor::init();

  std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("nexttoonz_" + name + "_" + std::to_string(TSystem::getProcessId()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  TFilePath out = TFilePath((dir / "x.png").wstring());

  ToonzScene scene;
  scene.getCurrentCamera()->setRes(TDimension(16, 16));

  MovieFrameFx::s_failFrame = failFrame;
  TRasterFxP fx             = new MovieFrameFx;
  RecordingListener listener;
  EndPort endPort;
  {
    MovieRenderer renderer(&scene, out, 1, false);
    renderer.setRenderSettings(
        scene.getProperties()->getOutputProperties()->getRenderSettings());
    renderer.setDpi(72, 72);
    renderer.addListener(&listener);
    renderer.getTRenderer()->addPort(&endPort);
    for (int f = 0; f < 3; ++f) {
      TFxPair pair;
      pair.m_frameA = fx;
      renderer.addFrame(f, pair);
    }
    renderer.start();
    processEventsUntil([&] { return endPort.m_finished > 0; },
                       std::chrono::seconds(10));
    // and what is posted after the renderer's end (MovieRenderer's own port
    // may be told after ours)
    processEventsUntil([] { return false; }, std::chrono::milliseconds(200));
    renderer.getTRenderer()->removePort(&endPort);
  }
  MovieFrameFx::s_failFrame = -1;

  int files = 0;
  for (int f = 1; f <= 3; ++f)
    if (TFileStatus(out.withFrame(f)).doesExist()) ++files;
  std::filesystem::remove_all(dir);
  return {listener.m_completed, listener.m_failed,
          listener.m_sequenceCompleted, endPort.m_finished, files};
}

}  // namespace

FX_IDENTIFIER(MovieFrameFx, "nexttoonzTestMovieFrameFx")

TEST(MovieRendererEnd, EveryFrameDoneTellsTheSequenceCompleted) {
  Outcome o = renderThreeFrames("movierenderer_ok", -1);
  EXPECT_EQ(o.rendererFinished, 1);
  EXPECT_EQ(o.completed, 3);
  EXPECT_EQ(o.failed, 0);
  EXPECT_EQ(o.sequenceCompleted, 1);
  EXPECT_EQ(o.files, 3);
}

// The behaviour as it is (the old bug of section 9.1): the frame that fails
// to compute is reported to the listeners and the render ends, but
// onSequenceCompleted() never comes. Step 11c changes this test.
TEST(MovieRendererEnd, AFailedFrameNeverTellsTheSequenceCompleted) {
  Outcome o = renderThreeFrames("movierenderer_fail", 1);
  EXPECT_EQ(o.rendererFinished, 1);
  EXPECT_EQ(o.failed, 1);
  EXPECT_EQ(o.completed + o.failed, 3);
  EXPECT_EQ(o.sequenceCompleted, 0);
}
