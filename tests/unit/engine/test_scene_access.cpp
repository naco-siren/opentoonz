// nt::SceneAccess and the ways of saving (step 20.1b of
// doc/nexttoonz_core_noqt.md, decision Q20.1-B): the engine on a scene that
// is the program's, as the application's. In both programs that render.

#include "../toonzlib/scene_canonical.h"
#include "engine_test_env.h"

#include "engine/ntrenderjob.h"
#include "engine/ntsceneaccess.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "tsystem.h"
#include "toutputproperties.h"

#include "toonz/childstack.h"
#include "toonz/levelset.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txsheet.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshlevel.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;

namespace {

std::string file(const std::string &name) {
  return project() + "/scenes/" + name + ".tnz";
}

std::unique_ptr<ToonzScene> load(const std::string &name) {
  const TFilePath path(file(name));
  EXPECT_TRUE(TProjectManager::instance()->loadSceneProject(path));
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(path);
  return scene;
}

std::unique_ptr<nt::Scene> adopt(ToonzScene &scene) {
  nt::Status status;
  std::unique_ptr<nt::Scene> adopted(
      nt::SceneAccess::adopt(engine(), &scene, &status));
  EXPECT_TRUE(adopted) << status.message();
  return adopted;
}

std::string read(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

void keepHash(void *context, const nt::FrameReport &report) {
  (*static_cast<std::map<int, std::string> *>(context))[report.frame] =
      report.bufferPixels;
}

std::map<int, std::string> render(nt::Scene &scene) {
  std::map<int, std::string> hashes;
  nt::Status status;
  std::unique_ptr<nt::RenderJob> job(scene.newRenderJob(nullptr, &status));
  EXPECT_TRUE(job) << status.message();
  if (!job) return hashes;
  job->setOutput(nt::Output::buffers);
  job->setFrameCallback(&keepHash, &hashes);
  status = job->run();
  EXPECT_TRUE(status.ok()) << status.message();
  return hashes;
}

// the icon's file, and whatever else a save may have left there
void forget(const std::string &name) {
  fs::remove(file(name));
  fs::remove(file(name) + ".bak");
  fs::remove_all(project() + "/scenes/sceneIcons");
}

bool anIcon() {
  const fs::path icons = project() + "/scenes/sceneIcons";
  return fs::is_directory(icons) && !fs::is_empty(icons);
}

}  // namespace

// What an adopted scene says and renders is what the engine's own does.
TEST(SceneAccess, IsTheSceneTheEngineWouldHaveOpened) {
  for (const char *name : {"raster_png_basic", "fx_blur_over_colorcard"}) {
    SCOPED_TRACE(name);
    nt::Status status;
    std::unique_ptr<nt::Scene> opened(
        engine()->openScene(file(name).c_str(), &status));
    ASSERT_TRUE(opened) << status.message();
    std::unique_ptr<ToonzScene> scene = load(name);
    std::unique_ptr<nt::Scene> adopted = adopt(*scene);
    ASSERT_TRUE(adopted);
    EXPECT_STREQ(adopted->name(), opened->name());
    EXPECT_STREQ(adopted->projectName(), opened->projectName());
    EXPECT_STREQ(adopted->output().path, opened->output().path);
    EXPECT_EQ(adopted->frameCount(), opened->frameCount());
    EXPECT_EQ(adopted->camera().xRes, opened->camera().xRes);
    const auto hashes = render(*opened);
    EXPECT_EQ(hashes.size(), 8u);
    EXPECT_EQ(render(*adopted), hashes);
  }
}

// The program's scene is there after the engine's, and what it changes in
// between shows.
TEST(SceneAccess, LeavesTheSceneToTheProgram) {
  std::unique_ptr<ToonzScene> scene  = load("raster_png_basic");
  std::unique_ptr<nt::Scene> adopted = adopt(*scene);
  EXPECT_EQ(adopted->output().to, 8);
  scene->getProperties()->getOutputProperties()->setRange(1, 2, 1);
  EXPECT_EQ(adopted->output().to, 3);
  EXPECT_EQ(render(*adopted).size(), 2u);
  adopted.reset();
  EXPECT_EQ(scene->getFrameCount(), 8);
  EXPECT_EQ(render(*adopt(*scene)).size(), 2u);
}

TEST(SceneAccess, SaysWhatItCannotDo) {
  nt::Status status;
  EXPECT_EQ(nt::SceneAccess::adopt(engine(), nullptr, &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
  std::unique_ptr<ToonzScene> scene = load("raster_png_basic");
  EXPECT_EQ(nt::SceneAccess::adopt(nullptr, scene.get(), &status), nullptr);
  std::unique_ptr<nt::Scene> adopted = adopt(*scene);
  EXPECT_EQ(adopted->newCleanupJob(&status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
  EXPECT_EQ(nt::SceneAccess::saveSubXsheet(adopted.get(), nullptr,
                                           file("x").c_str(), {})
                .code(),
            nt::Code::invalidArgument);
}

//-----------------------------------------------------------------------------
// Loading into the program's scene: what ToonzScene::load() makes of it

namespace {

// the scene as its file says it, whatever the order of its sets
std::string saved(ToonzScene &scene) {
  forget("saved");
  scene.save(TFilePath(file("saved")), nullptr, false);
  const std::string contents = read(file("saved"));
  forget("saved");
  EXPECT_FALSE(contents.empty());
  return nexttoonz_test::canonicalScene(contents);
}

// what ToonzScene::load() throws for the file; "" if nothing
std::string loadError(ToonzScene &scene, const std::string &path) {
  try {
    scene.load(TFilePath(path));
  } catch (TException &e) {
    return ::to_string(e.getMessage());
  }
  return "";
}

}  // namespace

TEST(SceneLoad, IntoTheProgramsScene) {
  for (const char *name :
       {"raster_png_basic", "fx_blur_over_colorcard", "subxsheet",
        "pegbar_hierarchy", "output_stretch"}) {
    SCOPED_TRACE(name);
    ToonzScene expected, scene;
    expected.load(TFilePath(file(name)));
    nt::Status status =
        nt::SceneAccess::load(engine(), &scene, file(name).c_str());
    EXPECT_TRUE(status.ok()) << status.message();
    EXPECT_EQ(scene.getScenePath(), expected.getScenePath());
    EXPECT_EQ(scene.getFrameCount(), expected.getFrameCount());
    EXPECT_EQ(scene.getVersionNumber(), expected.getVersionNumber());
    ASSERT_TRUE(scene.getProject());
    EXPECT_EQ(scene.getProject()->getProjectPath(),
              expected.getProject()->getProjectPath());
    EXPECT_FALSE(scene.isLoading());
    // the levels were loaded too
    ASSERT_EQ(scene.getLevelSet()->getLevelCount(),
              expected.getLevelSet()->getLevelCount());
    for (int i = 0; i < scene.getLevelSet()->getLevelCount(); ++i)
      EXPECT_EQ(scene.getLevelSet()->getLevel(i)->getFrameCount(),
                expected.getLevelSet()->getLevel(i)->getFrameCount());
    EXPECT_EQ(saved(scene), saved(expected));
  }
}

// The application shows the reader's message and goes on with what was read.
TEST(SceneLoad, TheReadersErrors) {
  forget("broken");
  const std::string whole = read(file("raster_png_basic"));
  const size_t middle     = whole.find("<xsheet>");
  ASSERT_NE(middle, std::string::npos);
  std::ofstream(file("broken"), std::ios::binary)
      << whole.substr(0, middle + 8) << "<nonsense>1</nonsense></xsheet></tnz>";
  for (const char *name : {"broken", "not_there"}) {
    SCOPED_TRACE(name);
    ToonzScene expected, scene;
    const std::string message = loadError(expected, file(name));
    ASSERT_FALSE(message.empty());
    nt::Status status =
        nt::SceneAccess::load(engine(), &scene, file(name).c_str());
    EXPECT_EQ(status.code(), nt::Code::badInput);
    EXPECT_EQ(status.message(), message);
    EXPECT_EQ(scene.getLevelSet()->getLevelCount(),
              expected.getLevelSet()->getLevelCount());
    EXPECT_FALSE(scene.isLoading());
  }
  forget("broken");
  ToonzScene scene;
  EXPECT_EQ(nt::SceneAccess::load(engine(), &scene, "").code(),
            nt::Code::invalidArgument);
  EXPECT_EQ(
      nt::SceneAccess::load(engine(), nullptr, file("subxsheet").c_str())
          .code(),
      nt::Code::invalidArgument);
  EXPECT_EQ(nt::SceneAccess::load(nullptr, &scene, file("subxsheet").c_str())
                .code(),
            nt::Code::invalidArgument);
}

//-----------------------------------------------------------------------------
// Saving: the same bytes as ToonzScene::save()

TEST(SceneSave, TheSameFileWithAndWithoutTheIcon) {
  std::unique_ptr<ToonzScene> scene = load("raster_png_basic");
  for (bool icon : {true, false}) {
    SCOPED_TRACE(icon);
    forget("saved");
    scene->save(TFilePath(file("saved")), nullptr, icon);
    const std::string expected = read(file("saved"));
    EXPECT_EQ(anIcon(), icon);
    ASSERT_FALSE(expected.empty());
    forget("saved");
    nt::SaveOptions options;
    options.icon = icon;
    EXPECT_TRUE(adopt(*scene)->save(file("saved").c_str(), options).ok());
    EXPECT_EQ(read(file("saved")), expected);
    EXPECT_EQ(anIcon(), icon);
  }
  forget("saved");
}

TEST(SceneSave, OneXsheetOfTheScene) {
  std::unique_ptr<ToonzScene> scene = load("subxsheet");
  const TFilePath path              = scene->getScenePath();
  TXsheet *sub                      = nullptr;
  for (int i = 0; i < scene->getLevelSet()->getLevelCount(); ++i)
    if (TXshChildLevel *child =
            scene->getLevelSet()->getLevel(i)->getChildLevel())
      sub = child->getXsheet();
  ASSERT_TRUE(sub);

  forget("sub");
  scene->save(TFilePath(file("sub")), sub, false);
  const std::string expected = read(file("sub"));
  ASSERT_FALSE(expected.empty());
  forget("sub");
  nt::SaveOptions options;
  options.icon = false;
  nt::Status status = nt::SceneAccess::saveSubXsheet(
      adopt(*scene).get(), sub, file("sub").c_str(), options);
  EXPECT_TRUE(status.ok()) << status.message();
  EXPECT_EQ(read(file("sub")), expected);
  EXPECT_NE(expected, read(file("subxsheet")));
  EXPECT_EQ(scene->getScenePath(), path);  // the scene's is still its own
  forget("sub");
}

// The application shows the system's messages, and one of its own otherwise.
TEST(SceneSave, TheSystemsErrorsApart) {
  std::unique_ptr<ToonzScene> scene = load("raster_png_basic");
  forget("read_only");
  fs::copy_file(file("raster_png_basic"), file("read_only"));
  fs::permissions(file("read_only"), fs::perms::owner_read);
  std::string message;
  try {
    scene->save(TFilePath(file("read_only")), nullptr, false);
  } catch (TSystemException &e) {
    message = ::to_string(e.getMessage());
  }
  ASSERT_FALSE(message.empty());
  scene = load("raster_png_basic");
  nt::Status status = adopt(*scene)->save(file("read_only").c_str());
  EXPECT_EQ(status.code(), nt::Code::environment);
  EXPECT_EQ(status.message(), message);
  fs::permissions(file("read_only"), fs::perms::owner_all);
  forget("read_only");
}
