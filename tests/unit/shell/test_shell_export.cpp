// The scene as pictures (core/shell, ShellExport; section 10 of
// doc/nexttoonz_native_shell_tools.md): the same ones as tcomposer's, where
// they go, and that what had been there stays when it is cancelled or fails.
// The movies are in test_shell_movie.mm.

#include "shell_test_env.h"

#include "shell/shellexport.h"

#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"

#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toutputproperties.h"
#include "trasterfx.h"

#include "tconvert.h"
#include "timage_io.h"
#include "tproperty.h"
#include "tthreadmessage.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>

namespace fs = std::filesystem;
using namespace shell_test;

namespace {

typedef ShellExport::Format Format;
typedef ShellExport::State State;

class ShellExportTest : public ShellTest {
public:
  fs::path folder;

  void SetUp() override {
    ShellTest::SetUp();
    folder = toFs(scratch()) / "exported";
    fs::remove_all(folder);
  }
  void TearDown() override {
    asked.answer = DocumentHost::Answer::DontSave;
    document.newScene();
    std::error_code e;
    fs::permissions(folder, fs::perms::owner_all, e);
    fs::remove_all(folder, e);
  }

  static fs::path toFs(const TFilePath &p) {
    return fs::u8path(::to_string(p.getWideString()));
  }
  static TFilePath path(const fs::path &p) {
    return TFilePath(::to_wstring(p.u8string()));
  }
  // hidden ones as well
  std::vector<std::string> names() const {
    std::vector<std::string> all;
    std::error_code e;
    for (fs::directory_iterator it(folder, e), end; !e && it != end; ++it)
      all.push_back(it->path().filename().u8string());
    std::sort(all.begin(), all.end());
    return all;
  }
  static std::string bytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  }
  static void put(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
  }

  ToonzScene *scene() const { return app.getCurrentScene()->getScene(); }
  TOutputProperties *output() const {
    return scene()->getProperties()->getOutputProperties();
  }
  bool open(const char *name) {
    return document.open(project() + "scenes" +
                         TFilePath(std::string(name) + ".tnz"));
  }
  ShellExport::Settings pictures(const wchar_t *name = L"shot") {
    ShellExport::Settings s = ShellExport::settings(app);
    s.format                = Format::Png;
    s.folder                = path(folder);
    s.name                  = name;
    return s;
  }
  // as a window does it, whose events the dispatcher's are
  static State finish(ShellExport &e) {
    const auto until =
        std::chrono::steady_clock::now() + std::chrono::seconds(120);
    while (e.work() < State::Done && std::chrono::steady_clock::now() < until) {
      const auto next =
          std::chrono::steady_clock::now() + std::chrono::milliseconds(5);
      std::thread wake([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
        TThread::mainThreadDispatcher()->post([] {});
      });
      TThread::mainThreadDispatcher()->waitUntil(
          [next] { return std::chrono::steady_clock::now() >= next; });
      wake.join();
    }
    return e.work();
  }
  State run(const ShellExport::Settings &s) {
    ShellExport e(app, *engine());
    e.start(s);
    const State state = finish(e);
    if (state == State::Failed) ADD_FAILURE() << ::to_string(e.problem());
    return state;
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(ShellExportTest, ThePicturesAreTcomposers) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  const int count = ShellExport::frameCount(app);
  ASSERT_GT(count, 4);
  ShellExport e(app, *engine());
  int prepared   = 0;
  bool isStarted = false;
  ASSERT_TRUE(e.start(pictures(), [&] {
    if (isStarted) return;
    EXPECT_EQ(e.framesTotal(), count);
    EXPECT_EQ(e.framesDone(), prepared++);
  }));
  isStarted = true;
  EXPECT_EQ(prepared, count + 1);
  ASSERT_EQ(finish(e), State::Done);
  EXPECT_TRUE(e.isOver());
  EXPECT_EQ(e.framesDone(), count);
  ASSERT_EQ((int)e.files().size(), count);
  EXPECT_EQ(e.files()[0], path(folder / "shot.0001.png"));
  EXPECT_EQ((int)names().size(), count);

  nt::Status status;
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), scene(), &status));
  ASSERT_TRUE(adopted);
  const fs::path other = folder / "tcomposer";
  std::unique_ptr<nt::RenderJob> job(
      adopted->newRenderJob((other / "shot..png").u8string().c_str(), &status));
  ASSERT_TRUE(job);
  ASSERT_TRUE(job->run().ok());
  std::set<std::string> different;
  for (const TFilePath &file : e.files()) {
    const std::string name = toFs(file).filename().u8string();
    ASSERT_FALSE(bytes(other / name).empty()) << name;
    EXPECT_EQ(bytes(toFs(file)), bytes(other / name)) << name;
    different.insert(bytes(toFs(file)));
  }
  EXPECT_GT(different.size(), 2u);
}

// The form says how large and how many: what else the output settings of the
// Qt application have does not change that, and stays theirs.
TEST_F(ShellExportTest, EachFrameOnceAndAsLargeAsTheCamera) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  const int count    = ShellExport::frameCount(app);
  TRenderSettings rs = output()->getRenderSettings();
  rs.m_shrinkX = rs.m_shrinkY = 2;
  rs.m_timeStretchTo          = 50;
  rs.m_stereoscopic           = true;
  output()->setRenderSettings(rs);
  output()->setRange(0, -1, 3);
  output()->setMultimediaRendering(1);
  ASSERT_EQ(run(pictures()), State::Done);
  const std::vector<std::string> all = names();
  ASSERT_EQ((int)all.size(), count);
  EXPECT_EQ(all.front(), "shot.0001.png");
  const TImageReaderP first(path(folder / all.front()));
  EXPECT_EQ(
      TDimension(first->getImageInfo()->m_lx, first->getImageInfo()->m_ly),
      scene()->getCurrentCamera()->getRes());
  EXPECT_EQ(output()->getMultimediaRendering(), 1);
  EXPECT_TRUE(output()->getRenderSettings() == rs);
  int from, to, step;
  output()->getRange(from, to, step);
  EXPECT_EQ(step, 3);
}

TEST_F(ShellExportTest, TheSceneSaysWhereItWentLast) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  ShellExport::Settings s = ShellExport::settings(app);
  EXPECT_EQ(s.name, L"pegbar_hierarchy");
  EXPECT_TRUE(s.isAll);
  EXPECT_EQ(s.to, ShellExport::frameCount(app));
  EXPECT_EQ(s.folder, scene()->decodeFilePath(TFilePath("+outputs")));

  // a name that TFilePath takes for a frame
  s.format = Format::Png;
  s.name   = L"shot_03";
  s.isAll  = false;
  s.from   = 2;
  s.to     = 3;
  EXPECT_EQ(ShellExport::fileName(s), L"shot_03.0002.png");
  ASSERT_EQ(run(s), State::Done);
  EXPECT_TRUE(document.isModified());
  for (const char *name : {"shot_03.0002.png", "shot_03.0003.png"})
    EXPECT_TRUE(fs::remove(toFs(s.folder) / name)) << name;
  EXPECT_EQ(output()->getPath().getWideString(), L"+outputs/shot_03.png");

  // (in the project, whose +outputs it is)
  const TFilePath copy = project() + "scenes" + "exported.tnz";
  ASSERT_TRUE(document.saveAs(copy));
  ASSERT_TRUE(document.newScene());
  ASSERT_TRUE(document.open(copy));
  const ShellExport::Settings t = ShellExport::settings(app);
  EXPECT_EQ(t.format, Format::Png);
  EXPECT_EQ(t.name, L"shot_03");
  EXPECT_EQ(t.folder, s.folder);
  EXPECT_FALSE(t.isAll);
  EXPECT_EQ(t.from, 2);
  EXPECT_EQ(t.to, 3);
  // the same once more is no change
  ASSERT_EQ(run(t), State::Done);
  EXPECT_FALSE(document.isModified());
  for (const char *name : {"shot_03.0002.png", "shot_03.0003.png"})
    fs::remove(toFs(s.folder) / name);
  ASSERT_TRUE(document.newScene());
  fs::remove(toFs(copy));
}

TEST_F(ShellExportTest, WhatIsThereIsWrittenOverWhenAllIsDone) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  for (const char *name : {"shot.0001.png", "shot_0002.png", "shot.0099.png",
                           "shot.png", "shot.0001.tif", "shots.0001.png"})
    put(folder / name, "old");
  ShellExport::Settings s = pictures();
  EXPECT_EQ(ShellExport::existing(s),
            (std::vector<TFilePath>{path(folder / "shot.0001.png"),
                                    path(folder / "shot_0002.png")}));
  s.isAll = false;
  s.from = s.to = 2;
  EXPECT_EQ(ShellExport::existing(s).size(), 1u);
  s.format = Format::Mp4;
  EXPECT_TRUE(ShellExport::existing(s).empty());
  put(folder / "shot.mp4", "old");
  EXPECT_EQ(ShellExport::existing(s).size(), 1u);

  ASSERT_EQ(run(pictures()), State::Done);
  EXPECT_GT(bytes(folder / "shot.0001.png").size(), 100u);
  EXPECT_EQ(bytes(folder / "shot.0099.png"), "old");
}

TEST_F(ShellExportTest, NothingIsLeftOfOneThatWasCancelled) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  put(folder / "shot.0001.png", "old");
  const std::vector<std::string> before = names();
  {  // while the frames are made ready
    ShellExport e(app, *engine());
    int asked = 0;
    e.start(pictures(), [&] {
      if (++asked == 2) e.cancel();
    });
    EXPECT_EQ(asked, 2);  // (the others were not made ready)
    EXPECT_EQ(finish(e), State::Canceled);
    EXPECT_TRUE(e.files().empty());
  }
  EXPECT_EQ(names(), before);
  {  // while they are rendered
    ShellExport e(app, *engine());
    ASSERT_TRUE(e.start(pictures()));
    e.cancel();
    EXPECT_EQ(finish(e), State::Canceled);
    EXPECT_TRUE(e.problem().empty());
  }
  EXPECT_EQ(names(), before);
  {  // and nobody waits for the end
    ShellExport e(app, *engine());
    ASSERT_TRUE(e.start(pictures()));
  }
  EXPECT_EQ(names(), before);
  EXPECT_EQ(bytes(folder / "shot.0001.png"), "old");
}

// The renderer's own preparations, after start() has returned: the window has
// its events, and one of them may be Cancel
TEST_F(ShellExportTest, ItCanBeCancelledBeforeTheFirstFrame) {
  ASSERT_TRUE(open("stage_showcase"));
  ShellExport e(app, *engine());
  bool isStarted = false;
  int calls      = 0;
  ASSERT_TRUE(e.start(pictures(), [&] {
    if (!isStarted) return;
    ++calls;
    EXPECT_EQ(e.framesDone(), 0);
    e.cancel();
  }));
  isStarted = true;
  EXPECT_EQ(finish(e), calls ? State::Canceled : State::Done);
  if (calls) {
    EXPECT_TRUE(names().empty());
  } else
    GTEST_SKIP() << "it was too fast";
}

TEST_F(ShellExportTest, AFullDiskIsSaid) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  put(folder / "shot.0001.png", "old");
  ShellExport e(app, *engine());
  e.setIsFull(true);
  ASSERT_TRUE(e.start(pictures()));
  EXPECT_EQ(finish(e), State::Failed);
  EXPECT_NE(e.problem().find(L"the disk is full"), std::wstring::npos)
      << ::to_string(e.problem());
  EXPECT_EQ(names(), std::vector<std::string>{"shot.0001.png"});
  EXPECT_EQ(bytes(folder / "shot.0001.png"), "old");
}

#ifndef _WIN32
TEST_F(ShellExportTest, AFolderThatCannotBeWrittenIntoIsSaid) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  fs::create_directories(folder);
  fs::permissions(folder, fs::perms::owner_read | fs::perms::owner_exec);
  std::error_code e;
  if (fs::create_directory(folder / "x", e)) GTEST_SKIP() << "may write all";
  ShellExport refused(app, *engine());
  EXPECT_FALSE(refused.start(pictures()));
  EXPECT_EQ(refused.work(), State::Failed);
  EXPECT_NE(refused.problem().find(L"permission"), std::wstring::npos);
  // nothing was changed for one that did not begin
  EXPECT_FALSE(document.isModified());

  ShellExport::Settings s = pictures();
  s.folder                = s.folder + TFilePath("below");
  ShellExport other(app, *engine());
  EXPECT_FALSE(other.start(s));
  EXPECT_NE(other.problem().find(L"cannot be made"), std::wstring::npos);
}
#endif

TEST_F(ShellExportTest, OnlyWhatAFileMayBeCalled) {
  for (const wchar_t *name : {L"shot", L"shot_03", L"v1.2", L"\u955c\u5934 3"})
    EXPECT_TRUE(ShellExport::isNameGood(name)) << ::to_string(name);
  for (const wchar_t *name :
       {L"", L".hidden", L"a/b", L"a:b", L" a", L"a ", L"a\nb"})
    EXPECT_FALSE(ShellExport::isNameGood(name)) << ::to_string(name);
  EXPECT_FALSE(ShellExport::isNameGood(std::wstring(300, L'a')));

  // and it is called that, whatever TFilePath makes of it
  ASSERT_TRUE(open("pegbar_hierarchy"));
  ShellExport::Settings s = pictures(L"v1.2 \u955c\u5934_7");
  s.isAll                 = false;
  s.from = s.to = 1;
  ASSERT_EQ(run(s), State::Done);
  EXPECT_EQ(names(), std::vector<std::string>{
                         ::to_string(L"v1.2 \u955c\u5934_7") + ".0001.png"});
  EXPECT_EQ(ShellExport::settings(app).name, s.name);
}

TEST_F(ShellExportTest, AnMp4HasNoMoreThanItsFormatAllows) {
  const auto isGood = [](int lx, int ly) {
    return ShellExport::isSizeGood(Format::Mp4, TDimension(lx, ly));
  };
  EXPECT_TRUE(isGood(16, 16));
  EXPECT_TRUE(isGood(4320, 8192));
  EXPECT_FALSE(isGood(8, 100));
  EXPECT_FALSE(isGood(8192, 4336));
  EXPECT_TRUE(ShellExport::isSizeGood(Format::Mov, TDimension(8192, 8192)));
  EXPECT_TRUE(ShellExport::isSizeGood(Format::Png, TDimension(1, 1)));
}

TEST_F(ShellExportTest, AnEmptySceneHasNothingToExport) {
  EXPECT_EQ(ShellExport::frameCount(app), 0);
  ShellExport e(app, *engine());
  EXPECT_FALSE(e.start(pictures()));
  EXPECT_FALSE(e.problem().empty());
  EXPECT_TRUE(names().empty());
}

// The options of a writer that this program does not have
TEST_F(ShellExportTest, TheQtApplicationsMovieOptionsStayInTheScene) {
  ASSERT_TRUE(open("pegbar_hierarchy"));
  TPropertyGroup *group = output()->getFileFormatProperties("webm");
  group->add(new TIntProperty("Quality", 1, 100, 37));
  const TFilePath copy = scratch() + "options.tnz";
  ASSERT_TRUE(document.saveAs(copy));
  ASSERT_TRUE(document.newScene());
  ASSERT_TRUE(document.open(copy));
  app.getCurrentScene()->setDirtyFlag(true);
  ASSERT_TRUE(document.save());
  EXPECT_NE(bytes(toFs(copy)).find("Quality"), std::string::npos);
  auto *quality = dynamic_cast<TIntProperty *>(
      output()->getFileFormatProperties("webm")->getProperty("Quality"));
  ASSERT_TRUE(quality);
  EXPECT_EQ(quality->getValue(), 37);
}
