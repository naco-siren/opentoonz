// What the application's Render command gives (application_render.h), for
// each thing it does otherwise than tcomposer: the table of section 9.16 of
// doc/nexttoonz_core_noqt.md. The frames are pinned
// (data/application_render.<platform>.txt, written with
// NEXTTOONZ_PINNED_WRITE=1), and next to them what tcomposer's way gives for
// the same scenes: the two stay as they are until the owner decides about
// known issue 104.

#include "application_render.h"
#include "engine_test_env.h"

#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"

#include "tfx.h"
#include "timage_io.h"
#include "tpassivecachemanager.h"
#include "trasterfx.h"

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

struct Rendered {
  std::string text;
  Render render;
};

Rendered renderAs(const Case &c) {
  Rendered r;
  std::unique_ptr<ToonzScene> scene = load(c.scene);
  if (c.change) c.change(*scene);
  const TPixel32 background = scene->getProperties()->getBgColor();
  const fs::path dir        = outDir(c.name);
  Options options;
  options.path       = TFilePath((dir / (std::string("x.") + c.type)).wstring());
  options.writeFiles = c.files;
  options.precompute = c.precompute;
  options.threads    = c.threads;
  TPassiveCacheManager::instance()->setEnabled(true);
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

// The two eyes are neither the same picture, nor (known issue 104) the same
// instant as tcomposer's right one.
TEST(ApplicationRender, TheRightEye) {
  const Render r = renderAs(named("stereo")).render;
  ASSERT_EQ(r.pixels.size(), 4u);
  const std::string tcomposer = tcomposers("output_stereo");
  for (const auto &p : r.pixels) {
    EXPECT_NE(p.second.left, p.second.right);
    EXPECT_NE(tcomposer.find(p.second.left), std::string::npos) << p.first;
    EXPECT_EQ(tcomposer.find(p.second.right), std::string::npos) << p.first;
  }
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
