// The desktop's runner of the external program fx (ffmpegio's
// installExternalProgramRunner(), step 13f of doc/nexttoonz_core_noqt.md),
// with a real program, macOS and Linux only (the Windows runner is
// CreateProcess): /bin/cp copies a red picture to a file of the test's, and
// the copy is there only with the runner installed.
//
// The rendered tile stays as it was either way: the fx has never brought
// its program's output back into the tile (it loads the output into a
// local raster, TImageReader::load(path, TRasterP &) replacing the
// pointer), and on macOS and Linux it never passed the arguments before
// 13f. Known issue 76, pinned here as it is.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "ffmpegio.h"
#include "tconvert.h"
#include "texternfx.h"
#include "timage_io.h"
#include "traster.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "ttile.h"

#include <string>

using nexttoonz_test::makeScratchDir;

namespace {

TTile greenTile() {
  TRaster32P ras(16, 8);
  ras->fill(TPixel32(0, 200, 0, 255));
  return TTile(ras);
}

int countColour(const TTile &tile, const TPixel32 &colour) {
  TRaster32P ras = tile.getRaster();
  int n          = 0;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) n += ras->pixels(y)[x] == colour;
  return n;
}

std::string quoted(const TFilePath &fp) {
  return "\"" + ::to_string(fp.getWideString()) + "\"";
}

// the fx: "/bin/cp <red.png> <copy.png>", with an output port as usual
void computeCopy(TTile &tile, const TFilePath &red, const TFilePath &copy) {
  TExternalProgramFx fx;
  fx.setExecutable(TFilePath("/bin/cp"), quoted(red) + " " + quoted(copy));
  fx.addPort("out", "png", false);
  fx.doCompute(tile, 0, TRenderSettings());
}

}  // namespace

#ifndef _WIN32
TEST(ExternalProgramRunner, TheDesktopRunsTheProgram) {
  TFilePath dir = makeScratchDir("externfx");
  TFilePath red = dir + "red.png";
  TRaster32P redRas(16, 8);
  redRas->fill(TPixel32(255, 0, 0, 255));
  TImageWriter::save(red, redRas);

  // the core's default: the program does not run
  TFilePath copy1 = dir + "copy1.png";
  TTile without   = greenTile();
  computeCopy(without, red, copy1);
  EXPECT_FALSE(TFileStatus(copy1).doesExist());
  EXPECT_EQ(countColour(without, TPixel32(0, 200, 0, 255)), 16 * 8);

  // the desktop's: it runs, with its arguments
  installExternalProgramRunner();
  TFilePath copy2 = dir + "copy2.png";
  TTile with      = greenTile();
  computeCopy(with, red, copy2);
  EXPECT_NE(setExternalProgramRunner(nullptr), nullptr);
  EXPECT_TRUE(TFileStatus(copy2).doesExist());
  // known issue 76: the tile is as it was
  EXPECT_EQ(countColour(with, TPixel32(0, 200, 0, 255)), 16 * 8);
}
#endif
