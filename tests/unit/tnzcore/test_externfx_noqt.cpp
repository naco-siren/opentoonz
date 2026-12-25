// The external program fx without a process (step 13f of
// doc/nexttoonz_core_noqt.md, D10: the core starts no processes), in both
// builds and in the iPad simulator: an fx type nobody declared falls back to
// TExternalProgramFx; without a runner its program does not run and the
// tile is left as it was (what the iPad did since step 10h); with one, the
// runner gets the executable and the arguments with the fx's variables in
// place.

#include <gtest/gtest.h>

#include "texternfx.h"
#include "tfx.h"
#include "traster.h"
#include "trasterfx.h"
#include "ttile.h"

#include <string>

namespace {

TTile greenTile() {
  TRaster32P ras(16, 8);
  ras->fill(TPixel32(0, 200, 0, 255));
  return TTile(ras);
}

bool sameAsGreen(const TTile &tile) {
  TRaster32P ras = tile.getRaster();
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      if (ras->pixels(y)[x] != TPixel32(0, 200, 0, 255)) return false;
  return true;
}

int g_runs = 0;
std::string g_executable, g_args;
bool recordRun(const std::string &executable, const std::string &args) {
  ++g_runs;
  g_executable = executable;
  g_args       = args;
  return true;
}

}  // namespace

TEST(ExternalProgramFx, AnUnknownFxTypeFallsBackToIt) {
  TFxP fx = TFx::create("nexttoonzNoSuchFxType");
  ASSERT_TRUE(fx);
  EXPECT_NE(dynamic_cast<TExternalProgramFx *>(fx.getPointer()), nullptr);
}

TEST(ExternalProgramFx, WithoutARunnerNothingRuns) {
  // the core's default: none
  EXPECT_EQ(setExternalProgramRunner(nullptr), nullptr);
  TExternalProgramFx fx;
  fx.setExecutable(TFilePath("/nonexistent/program"), "$out");
  fx.addPort("out", "png", false);
  TTile tile = greenTile();
  fx.doCompute(tile, 0, TRenderSettings());
  EXPECT_TRUE(sameAsGreen(tile));  // as it was: no output was written
}

TEST(ExternalProgramFx, TheRunnerGetsTheCommand) {
  g_runs = 0;
  ASSERT_EQ(setExternalProgramRunner(&recordRun), nullptr);
  TExternalProgramFx fx;
  fx.setExecutable(TFilePath("/x/program"), "-a $out -b $$");
  fx.addPort("out", "png", false);
  TTile tile = greenTile();
  fx.doCompute(tile, 0, TRenderSettings());
  EXPECT_EQ(setExternalProgramRunner(nullptr), &recordRun);

  ASSERT_EQ(g_runs, 1);
  EXPECT_EQ(g_executable, "/x/program");
  // " -a \"<a temporary .png>\" -b $": a space first, the output port's
  // temporary file quoted, "$$" as "$"
  EXPECT_EQ(g_args.substr(0, 5), " -a \"");
  EXPECT_NE(g_args.find(".png\" -b $"), std::string::npos) << g_args;
  EXPECT_TRUE(sameAsGreen(tile));  // the recording runner wrote nothing
}
