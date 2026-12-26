// Fx placeholders (include/stdfx/fxplaceholder.h, step 19e of
// doc/nexttoonz_core_noqt.md). This program does not link the GPU fxs
// (tnzstdfxgl) and installs the placeholders (../toonzlib/
// toonzlib_test_main.cpp): the reference scenes with shader fxs and the
// flow paint brush load, and saved again they are the scenes the real fxs
// save (tests/unit/toonzlib/test_gpu_fx_resave.cpp pins those, in a canonical
// form: scene_canonical.h); a placeholder draws nothing and says so once in
// a render.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"
#include "scene_canonical.h"

#include "stdfx/fxplaceholder.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "tfx.h"
#include "tmessage.h"
#include "trasterfx.h"
#include "ttile.h"
#include "toonz/fxdag.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/imagestyles.h"
#include "toonz/tcolumnfx.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

const char* const kGpuScenes[] = {"shader_fx", "fx_sweep_gpu_a",
                                  "fx_sweep_gpuin_a"};

std::string readFile(const TFilePath& path) {
  std::ifstream in(::to_string(path.getWideString()), std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

// the real fxs' save, pinned by the toonzlib tests (read only here)
std::string pinnedResave(const std::string& name) {
  return readFile(TFilePath(std::string(NEXTTOONZ_TOONZLIB_DATA_DIR) +
                            "/../../toonzlib/data/resave_gpu/" + name +
                            ".txt"));
}

// the placeholders among the scene's fxs (in zerary columns too), by type
std::multiset<std::string> placeholders(ToonzScene& scene) {
  std::multiset<std::string> types;
  TFxSet* fxs = scene.getXsheet()->getFxDag()->getInternalFxs();
  for (int i = 0; i < fxs->getFxCount(); ++i)
    if (FxPlaceholders::isPlaceholder(fxs->getFx(i)))
      types.insert(fxs->getFx(i)->getFxType());
  TXsheet* xsh = scene.getXsheet();
  for (int c = 0; c < xsh->getColumnCount(); ++c) {
    TFx* fx = xsh->getColumn(c) ? xsh->getColumn(c)->getFx() : nullptr;
    if (auto* zc = dynamic_cast<TZeraryColumnFx*>(fx))
      if (FxPlaceholders::isPlaceholder(zc->getZeraryFx()))
        types.insert(zc->getZeraryFx()->getFxType());
  }
  return types;
}

// (this program declares no shader fx: stdfx/shaderprograms.h)
TRasterFx* placeholderIn(ToonzScene& scene, const std::string& type) {
  TFxSet* fxs = scene.getXsheet()->getFxDag()->getInternalFxs();
  for (int i = 0; i < fxs->getFxCount(); ++i)
    if (fxs->getFx(i)->getFxType() == type)
      return dynamic_cast<TRasterFx*>(fxs->getFx(i));
  return nullptr;
}

std::vector<std::string> g_warnings;
void keep(const TMessage& m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}

// TRasterFx::doCompute() is protected
struct DoCompute : TRasterFx {
  static void call(TRasterFx* fx, TTile& tile, double frame,
                   const TRenderSettings& ri) {
    (fx->*(&DoCompute::doCompute))(tile, frame, ri);
  }
};

}  // namespace

TEST(FxPlaceholders, GpuScenesSaveBackWhatTheRealFxsSave) {
  for (const char* name : kGpuScenes) {
    SCOPED_TRACE(name);
    const TFilePath project =
        nexttoonz_test::copyFixtureProject(std::string("placeholder_") + name);
    const TFilePath resaved =
        project + "scenes" + (std::string(name) + "_resaved.tnz");
    ToonzScene scene;
    TImageStyle::setCurrentScene(&scene);
    scene.load(project + "scenes" + (std::string(name) + ".tnz"));
    TImageStyle::setCurrentScene(nullptr);
    ASSERT_GT(scene.getXsheet()->getColumnCount(), 0);
    EXPECT_FALSE(placeholders(scene).empty());
    scene.save(resaved, nullptr, /*saveSceneIcon=*/false);

    const std::string pinned = pinnedResave(name);
    ASSERT_FALSE(pinned.empty());
    EXPECT_EQ(nexttoonz_test::canonicalScene(readFile(resaved)), pinned);
  }
}

TEST(FxPlaceholders, TheTypesAreTheScenesGpuFxs) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/shader_fx.tnz"));
  EXPECT_EQ(placeholders(scene),
            std::multiset<std::string>({"SHADER_sunflare"}));

  ToonzScene iwa;
  iwa.load(nexttoonz_test::fixturePath("scenes/fx_sweep_iwa_a.tnz"));
  // the fxs of that scene are the real ones, but for OpenCV's where there is
  // none
  for (const std::string& type : placeholders(iwa))
    EXPECT_EQ(type, "STD_iwa_BloomFx");
}

TEST(FxPlaceholders, DrawNothingAndSaySoOnce) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/fx_sweep_gpuin_a.tnz"));
  TRasterFx* blend = placeholderIn(scene, "SHADER_HSLBlendGPU");
  ASSERT_TRUE(blend);
  ASSERT_TRUE(FxPlaceholders::isPlaceholder(blend));
  // its ports, connected as in the file
  EXPECT_EQ(blend->getInputPortCount(), 2);

  // where its inputs are (they are there on frame 1 only), so that a render
  // comes to it
  TRectD box;
  EXPECT_TRUE(blend->getBBox(0, box, TRenderSettings()));
  EXPECT_FALSE(box.isEmpty());

  g_warnings.clear();
  TMessageSink previous = setMessageSink(&keep);
  TRaster32P ras(16, 8);
  ras->fill(TPixel32::Red);
  TTile tile(ras);
  DoCompute::call(blend, tile, 0, TRenderSettings());
  DoCompute::call(blend, tile, 1, TRenderSettings());
  setMessageSink(previous);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      ASSERT_EQ(ras->pixels(y)[x], TPixel32::Transparent);
  ASSERT_EQ(g_warnings.size(), 1u);
  EXPECT_NE(g_warnings[0].find("SHADER_HSLBlendGPU"), std::string::npos)
      << g_warnings[0];

  // a clone is a placeholder with the same ports and parameters
  TFxP copy = blend->clone(false);
  EXPECT_TRUE(FxPlaceholders::isPlaceholder(copy.getPointer()));
  EXPECT_EQ(copy->getFxType(), "SHADER_HSLBlendGPU");
  EXPECT_EQ(copy->getInputPortCount(), 2);
  for (int p = 0; p < 2; ++p)
    EXPECT_EQ(copy->getInputPortName(p), blend->getInputPortName(p));
}

TEST(FxPlaceholders, InstallingTwiceIsOnce) {
  // the test main installed them
  EXPECT_FALSE(FxPlaceholders::install());
}
