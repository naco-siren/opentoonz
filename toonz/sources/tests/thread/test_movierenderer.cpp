// MovieRenderer's end, before step 11 of doc/nexttoonz_core_noqt.md changes
// it (step 11a: characterization, written against the code as it is), on
// the Qt main thread dispatcher as in tcomposer.
//
// tcomposer rendered through MovieRenderer and left its event loop only in
// its listener's onSequenceCompleted(), which did not come after a render in
// which a frame failed to compute (onRenderFailure sets m_failure, and
// onRenderFinished then skipped the listeners): tcomposer, given such a
// frame, waited for ever (known issue 54, pinned in step 11a). Since step
// 11c the listeners hear onSequenceFailed() instead, and the engine's render
// job ends on either.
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

#include "tmessage.h"
#include "ttextservice.h"
#include "toonz/boardsettings.h"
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
#include <vector>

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
  std::atomic<int> m_completed{0}, m_failed{0}, m_sequenceCompleted{0},
      m_sequenceFailed{0};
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
  void onSequenceFailed(const TFilePath &) override { ++m_sequenceFailed; }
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
  int completed, failed, sequenceCompleted, sequenceFailed, rendererFinished,
      files, filesInFolder;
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

// withBoard: a clapperboard of two frames (a file of its own for an image
// sequence)
Outcome renderThreeFrames(const std::string &name, int failFrame,
                          bool withBoard = false) {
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
  if (withBoard) {
    BoardSettings *board =
        scene.getProperties()->getOutputProperties()->getBoardSettings();
    board->setActive(true);
    board->setDuration(2);
  }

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
  int filesInFolder = 0;
  for (const auto &entry : std::filesystem::directory_iterator(dir)) {
    (void)entry;
    ++filesInFolder;
  }
  std::filesystem::remove_all(dir);
  return {listener.m_completed,         listener.m_failed,
          listener.m_sequenceCompleted, listener.m_sequenceFailed,
          endPort.m_finished,           files,
          filesInFolder};
}

}  // namespace

FX_IDENTIFIER(MovieFrameFx, "nexttoonzTestMovieFrameFx")

TEST(MovieRendererEnd, EveryFrameDoneTellsTheSequenceCompleted) {
  Outcome o = renderThreeFrames("movierenderer_ok", -1);
  EXPECT_EQ(o.rendererFinished, 1);
  EXPECT_EQ(o.completed, 3);
  EXPECT_EQ(o.failed, 0);
  EXPECT_EQ(o.sequenceCompleted, 1);
  EXPECT_EQ(o.sequenceFailed, 0);
  EXPECT_EQ(o.files, 3);
}

// Known issue 54, fixed in step 11c: the frame that fails to compute is
// reported to the listeners, the render ends, and the listeners hear that it
// ended, as a failed sequence.
TEST(MovieRendererEnd, AFailedFrameEndsTheSequenceAsFailed) {
  Outcome o = renderThreeFrames("movierenderer_fail", 1);
  EXPECT_EQ(o.rendererFinished, 1);
  EXPECT_EQ(o.failed, 1);
  EXPECT_EQ(o.completed + o.failed, 3);
  EXPECT_EQ(o.sequenceCompleted, 0);
  EXPECT_EQ(o.sequenceFailed, 1);
}

// Step 18c, decision Q18-A: without a text service the clapperboard is left
// out of the render (no file of its own beside the image sequence), and
// said so once.
namespace {
std::vector<std::string> g_warnings;
void keepWarning(const TMessage &m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}
}  // namespace

TEST(MovieRendererText, WithoutATextServiceTheBoardIsLeftOutOnce) {
  g_warnings.clear();
  TMessageSink previousSink = setMessageSink(&keepWarning);
  TTextService::Service *previous =
      TTextService::setService(TTextService::none());
  Outcome o = renderThreeFrames("movierenderer_noboard", -1, true);
  TTextService::setService(previous);
  setMessageSink(previousSink);
  EXPECT_EQ(o.completed, 3);
  EXPECT_EQ(o.sequenceCompleted, 1);
  EXPECT_EQ(o.files, 3);
  EXPECT_EQ(o.filesInFolder, 3);
  ASSERT_EQ(g_warnings.size(), 1u);
  EXPECT_NE(g_warnings[0].find("clapperboard"), std::string::npos)
      << g_warnings[0];
}
