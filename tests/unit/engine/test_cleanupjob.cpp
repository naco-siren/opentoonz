// nt::CleanupJob, SceneOpen::noResources and Scene::save (step 11.2b of
// doc/nexttoonz_core_noqt.md): tcleanup's cleanup through the engine. In
// the render and the scenes test programs. Each test cleans up a fresh copy
// of the reference project (a cleanup writes into it). What the written
// files hold is compared with tcleanup's, byte for byte, by the A/B tool
// of step 11.2a; here the tests look at the reports, the files and the
// statuses.

#include "engine_test_env.h"

#include "engine/ntcleanupjob.h"
#include "engine/ntconvertjob.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;
using engine_test::scratch;

namespace {

// a fresh copy of the reference project for one test
fs::path freshProject(const std::string &name) {
  fs::path dir = fs::path(scratch()) / "cleanup" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  fs::copy(project(), dir / "project", fs::copy_options::recursive);
  return dir / "project";
}

struct Recorder {
  std::vector<std::string> lines;  // "<event> <field>"
  std::vector<std::string> files;  // levelDone's
  static void record(void *context, const nt::CleanupReport &r) {
    Recorder *self = static_cast<Recorder *>(context);
    switch (r.event) {
    case nt::CleanupEvent::level:
      self->lines.push_back(std::string("level ") + r.level + " " + r.target);
      break;
    case nt::CleanupEvent::frame:
      self->lines.push_back(std::string("frame ") + r.frameId);
      break;
    case nt::CleanupEvent::skipped:
      self->lines.push_back(std::string("skipped ") + r.frameId);
      break;
    case nt::CleanupEvent::missing:
      self->lines.push_back(std::string("missing ") + r.text);
      break;
    case nt::CleanupEvent::note:
      self->lines.push_back(std::string("note ") + r.text);
      break;
    case nt::CleanupEvent::error:
      self->lines.push_back(std::string("error ") + r.text);
      break;
    case nt::CleanupEvent::levelDone: {
      self->lines.push_back(std::string("done ") + r.level);
      std::istringstream in(r.files);
      for (std::string f; std::getline(in, f);) self->files.push_back(f);
      break;
    }
    }
  }
  int count(const std::string &prefix) const {
    return (int)std::count_if(lines.begin(), lines.end(), [&](const std::string &l) {
      return l.compare(0, prefix.size(), prefix) == 0;
    });
  }
};

std::unique_ptr<nt::Scene> openNoResources(const fs::path &scene,
                                           nt::Status *status = nullptr) {
  return std::unique_ptr<nt::Scene>(engine()->openScene(
      scene.string().c_str(), status, nt::SceneOpen::noResources));
}

std::string read(const fs::path &file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

}  // namespace

TEST(CleanupJob, CleansTheFullRasterLevelsOfAScene) {
  fs::path p = freshProject("scene");
  nt::Status status;
  auto scene = openNoResources(p / "scenes" / "raster_png_basic.tnz", &status);
  ASSERT_TRUE(scene) << status.message();
  std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(&status));
  ASSERT_TRUE(job) << status.message();
  EXPECT_STREQ(job->projectName(), "reference_project");
  Recorder recorder;
  job->setReportCallback(&Recorder::record, &recorder);
  nt::Status ran = job->run();
  ASSERT_TRUE(ran.ok()) << ran.message();
  EXPECT_FALSE(job->stopped());
  EXPECT_EQ(job->levelsDone(), 1);

  ASSERT_GE(recorder.lines.size(), 4u);
  EXPECT_EQ(recorder.lines[0], "level bg_gradient +drawings/bg_gradient.tlv");
  EXPECT_EQ(recorder.lines[1], "frame 0001");
  // known issue 66, fixed in step 11.2c: the default cleanup palette is
  // found (it was "... is not found!" after the first frame)
  EXPECT_EQ(recorder.lines[2], "frame 0002");
  EXPECT_EQ(recorder.count("note "), 0);
  EXPECT_EQ(recorder.count("frame "), 8);
  EXPECT_EQ(recorder.lines.back(), "done bg_gradient");

  // the files it says it wrote, and they are there
  std::vector<std::string> names;
  for (const std::string &f : recorder.files) {
    EXPECT_TRUE(fs::is_regular_file(f)) << f;
    names.push_back(fs::path(f).filename().string());
  }
  EXPECT_EQ(names, (std::vector<std::string>{"bg_gradient.tlv", "bg_gradient.tpl",
                                             "bg_gradient_np.tlv",
                                             "bg_gradient_np.tpl"}));

  // the scene is the caller's to save
  std::string original = read(p / "scenes" / "raster_png_basic.tnz");
  EXPECT_EQ(original.find("bg_gradient.tlv"), std::string::npos);
  ASSERT_TRUE(scene->save(nullptr).ok());
  std::string saved = read(p / "scenes" / "raster_png_basic.tnz");
  EXPECT_NE(saved.find("\"+drawings/bg_gradient.tlv\""), std::string::npos);
  EXPECT_NE(saved.find("<scannedPath>"), std::string::npos);
  EXPECT_EQ(read(p / "scenes" / "raster_png_basic.tnz.bak"), original);
  EXPECT_TRUE(fs::is_regular_file(p / "scenes" / "sceneIcons" / "raster_png_basic .png"));

  EXPECT_EQ(job->run().code(), nt::Code::invalidArgument);  // once
}

TEST(CleanupJob, ASecondCleanupSkipsAndOverwriteAllRedoesTheSame) {
  fs::path p = freshProject("again");
  fs::path tnz = p / "scenes" / "raster_png_basic.tnz";
  {
    auto scene = openNoResources(tnz);
    ASSERT_TRUE(scene);
    std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
    ASSERT_TRUE(job->run().ok());
    ASSERT_TRUE(scene->save(nullptr).ok());
  }
  std::string level = read(p / "drawings" / "bg_gradient.tlv");
  {
    auto scene = openNoResources(tnz);
    std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
    Recorder recorder;
    job->setReportCallback(&Recorder::record, &recorder);
    ASSERT_TRUE(job->run().ok());
    EXPECT_EQ(recorder.count("skipped "), 8);
    EXPECT_EQ(recorder.count("note "), 0);
    EXPECT_EQ(read(p / "drawings" / "bg_gradient.tlv"), level);
  }
  {
    auto scene = openNoResources(tnz);
    std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
    job->setOverwriteAll(true);
    Recorder recorder;
    job->setReportCallback(&Recorder::record, &recorder);
    ASSERT_TRUE(job->run().ok());
    EXPECT_EQ(recorder.count("skipped "), 0);
    EXPECT_EQ(recorder.count("frame "), 8);
    EXPECT_EQ(read(p / "drawings" / "bg_gradient.tlv"), level);
  }
}

// Known issue 67: -overwriteNoPaint on a level cleaned before made its
// nopaint folder from the coded path ("+drawings/nopaint", in the current
// folder), failed, and gave up saying ok, having done nothing. It cleans the
// level again into the copy without paint now; the level itself, and the
// path the scene has for it, stay.
TEST(CleanupJob, OverwriteNoPaintOnACleanedLevelWritesTheCopyOnly) {
  fs::path p = freshProject("nopaint");
  fs::path tnz = p / "scenes" / "raster_png_basic.tnz";
  {
    auto scene = openNoResources(tnz);
    std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
    ASSERT_TRUE(job->run().ok());
    ASSERT_TRUE(scene->save(nullptr).ok());
  }
  const std::string level = read(p / "drawings" / "bg_gradient.tlv");
  const fs::path copy     = p / "drawings" / "nopaint" / "bg_gradient_np.tlv";
  ASSERT_TRUE(fs::exists(copy));
  fs::remove(copy);
  auto scene = openNoResources(tnz);
  std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
  job->setOverwriteNoPaint(true);
  Recorder recorder;
  job->setReportCallback(&Recorder::record, &recorder);
  EXPECT_TRUE(job->run().ok());
  EXPECT_FALSE(job->stopped());
  ASSERT_FALSE(recorder.lines.empty());
  EXPECT_EQ(recorder.lines.front(),
            "level bg_gradient +drawings/nopaint/bg_gradient_np.tlv");
  EXPECT_EQ(recorder.count("frame "), 8);
  EXPECT_EQ(recorder.count("error "), 0);
  EXPECT_EQ(read(p / "drawings" / "bg_gradient.tlv"), level);
  EXPECT_TRUE(fs::exists(copy));
  ASSERT_TRUE(scene->save(nullptr).ok());
  const std::string text = read(tnz);
  EXPECT_NE(text.find("\"+drawings/bg_gradient.tlv\""), std::string::npos);
  EXPECT_EQ(text.find("nopaint"), std::string::npos);
}

// ... and when the nopaint folder cannot be made, it says so
TEST(CleanupJob, OverwriteNoPaintWithoutAFolderFails) {
  fs::path p = freshProject("nopaint_fails");
  fs::path tnz = p / "scenes" / "raster_png_basic.tnz";
  {
    auto scene = openNoResources(tnz);
    std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
    ASSERT_TRUE(job->run().ok());
    ASSERT_TRUE(scene->save(nullptr).ok());
  }
  const std::string level = read(p / "drawings" / "bg_gradient.tlv");
  fs::remove_all(p / "drawings" / "nopaint");
  std::ofstream(p / "drawings" / "nopaint") << "a file in the way";
  auto scene = openNoResources(tnz);
  std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
  job->setOverwriteNoPaint(true);
  const nt::Status status = job->run();
  EXPECT_EQ(status.code(), nt::Code::environment);
  EXPECT_NE(std::string(status.message()).find("nopaint"), std::string::npos);
  EXPECT_EQ(read(p / "drawings" / "bg_gradient.tlv"), level);
}

TEST(CleanupJob, ASceneWithNothingToCleanUp) {
  fs::path p = freshProject("nothing");
  auto scene = openNoResources(p / "scenes" / "toonz_raster_basic.tnz");
  ASSERT_TRUE(scene);
  std::unique_ptr<nt::CleanupJob> job(scene->newCleanupJob(nullptr));
  Recorder recorder;
  job->setReportCallback(&Recorder::record, &recorder);
  EXPECT_TRUE(job->run().ok());
  EXPECT_EQ(job->levelsDone(), 0);
  EXPECT_TRUE(recorder.lines.empty());
}

TEST(CleanupJob, ASettingsFileCleansItsTif) {
  fs::path p = freshProject("settings");
  // the scene's cleanup parameters as a .cln, and a tif beside it
  std::string tnz = read(p / "scenes" / "raster_png_basic.tnz");
  std::smatch m;
  ASSERT_TRUE(std::regex_search(
      tnz, m, std::regex("<cleanupParameters>([\\s\\S]*?)</cleanupParameters>")));
  std::ofstream(p / "scenes" / "sheet.cln") << m[1].str();
  // any tif will do: a converted frame of the project
  nt::Status status;
  std::unique_ptr<nt::ConvertJob> convert(engine()->newConvertJob(
      (p / "drawings" / "card_main..png").string().c_str(),
      (p / "scenes" / "sheet..tif").string().c_str(), &status));
  ASSERT_TRUE(convert) << status.message();
  ASSERT_TRUE(convert->run().ok());
  convert.reset();

  std::unique_ptr<nt::CleanupJob> job(
      engine()->newCleanupJob((p / "scenes" / "sheet.cln").string().c_str(), &status));
  ASSERT_TRUE(job) << status.message();
  EXPECT_STREQ(job->projectName(), "reference_project");
  Recorder recorder;
  job->setReportCallback(&Recorder::record, &recorder);
  nt::Status ran = job->run();
  ASSERT_TRUE(ran.ok()) << ran.message();
  ASSERT_GE(recorder.lines.size(), 4u);
  EXPECT_EQ(recorder.lines[0].rfind("note tifImagePath : ", 0), 0u) << recorder.lines[0];
  // sheet.tif is not there, the sequence sheet..tif is
  EXPECT_EQ(recorder.lines[1].rfind("note change the source path to : ", 0), 0u)
      << recorder.lines[1];
  EXPECT_EQ(recorder.lines[2], "note expose done. frameLength : 1");
  EXPECT_EQ(recorder.lines[3], "level sheet +drawings/sheet.tlv");
  EXPECT_TRUE(fs::is_regular_file(p / "drawings" / "sheet.tlv"));
}

TEST(CleanupJob, Errors) {
  fs::path p = freshProject("errors");
  nt::Status status;
  // a settings file in no project
  fs::path loose = p.parent_path() / "loose.cln";
  std::ofstream(loose) << "\n";
  EXPECT_FALSE(engine()->newCleanupJob(loose.string().c_str(), &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
  EXPECT_STREQ(status.message(), "Couldn't find the project");

  // a settings file whose tif is not there: as tcleanup, the sequence
  // name..tif is loaded all the same, and its frame is missing
  std::ofstream(p / "scenes" / "nothing.cln") << "\n";
  std::unique_ptr<nt::CleanupJob> job(
      engine()->newCleanupJob((p / "scenes" / "nothing.cln").string().c_str(), &status));
  ASSERT_TRUE(job) << status.message();
  Recorder recorder;
  job->setReportCallback(&Recorder::record, &recorder);
  EXPECT_TRUE(job->run().ok());
  EXPECT_EQ(recorder.count("missing     *error* missed frame"), 1);

  // a scene opened as a file only
  std::unique_ptr<nt::Scene> file(engine()->openScene(
      (p / "scenes" / "raster_png_basic.tnz").string().c_str(), &status,
      nt::SceneOpen::fileOnly));
  ASSERT_TRUE(file);
  EXPECT_FALSE(file->newCleanupJob(&status));
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
  EXPECT_EQ(file->save(nullptr).code(), nt::Code::invalidArgument);

  // a scene that is not there, without its resources
  EXPECT_FALSE(openNoResources(p / "scenes" / "nope.tnz", &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
  EXPECT_EQ(std::string(status.message()).rfind("can't read ", 0), 0u) << status.message();
}
