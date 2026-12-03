// The desktop's runner of the external program fx (ffmpegio's
// installExternalProgramRunner(), step 13f of doc/nexttoonz_core_noqt.md),
// with a real program, macOS and Linux only (the Windows runner is
// CreateProcess, with the arguments). No program installs it for now
// (decision Q13f-C: the fx starts no program; cli_tcomposer checks that
// tcomposer has none), so the tests install it themselves.
//
// On macOS and Linux the runner executes the program without its arguments
// for now (decision Q13f-B, kPassArgumentsOnUnix in
// ffmpegio/externalprogram.cpp): before 13f the command line there was the
// program and an uninitialised buffer, so they never reached it. A script
// that writes its argument count shows the program runs, with none.
//
// The rendered tile stays as it was either way: the fx has never brought
// its program's output back into the tile (it loads the output into a
// local raster, TImageReader::load(path, TRasterP &) replacing the
// pointer). Known issue 76, pinned here as it is.
//
// The DISABLED_ test is what passing the arguments would look like: /bin/cp
// copies a red picture to the output port's file. It is for the day the
// owner decides to pass them; its last check (the tile turns red) also
// needs the read-back fixed.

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

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using nexttoonz_test::makeScratchDir;

namespace {

const TPixel32 kGreen(0, 200, 0, 255);
const TPixel32 kRed(255, 0, 0, 255);

TTile greenTile() {
  TRaster32P ras(16, 8);
  ras->fill(kGreen);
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

std::filesystem::path stdPath(const TFilePath &fp) {
  return std::filesystem::path(::to_string(fp.getWideString()));
}

std::string readText(const TFilePath &fp) {
  std::ifstream in(stdPath(fp));
  return std::string(std::istreambuf_iterator<char>(in), {});
}

// an fx running `executable` with `args`, with an output port as usual
void compute(TTile &tile, const TFilePath &executable,
             const std::string &args) {
  TExternalProgramFx fx;
  fx.setExecutable(executable, args);
  fx.addPort("out", "png", false);
  fx.doCompute(tile, 0, TRenderSettings());
}

// a shell script that writes how many arguments it got into `countFile`
TFilePath argumentCounter(const TFilePath &dir, const TFilePath &countFile) {
  TFilePath script = dir + "count_args.sh";
  {
    std::ofstream out(stdPath(script));
    out << "#!/bin/sh\necho $# > " << quoted(countFile) << "\n";
  }
  std::filesystem::permissions(stdPath(script),
                               std::filesystem::perms::owner_all);
  return script;
}

}  // namespace

#ifndef _WIN32
TEST(ExternalProgramRunner, TheDesktopRunsTheProgramWithoutArguments) {
  TFilePath dir    = makeScratchDir("externfx");
  TFilePath count1 = dir + "count1.txt", count2 = dir + "count2.txt";

  // the core's default: the program does not run
  TTile without = greenTile();
  compute(without, argumentCounter(dir, count1), "-a $out -b x");
  EXPECT_FALSE(TFileStatus(count1).doesExist());
  EXPECT_EQ(countColour(without, kGreen), 16 * 8);

  // the desktop's: it runs, without its arguments
  installExternalProgramRunner();
  TTile with = greenTile();
  compute(with, argumentCounter(dir, count2), "-a $out -b x");
  EXPECT_NE(setExternalProgramRunner(nullptr), nullptr);
  ASSERT_TRUE(TFileStatus(count2).doesExist());
  EXPECT_EQ(readText(count2), "0\n");
  // known issue 76: the tile is as it was
  EXPECT_EQ(countColour(with, kGreen), 16 * 8);
}

// For kPassArgumentsOnUnix = true (known issue 76).
TEST(ExternalProgramRunner, DISABLED_TheDesktopPassesTheArguments) {
  TFilePath dir = makeScratchDir("externfx_args");
  TFilePath red = dir + "red.png";
  TRaster32P redRas(16, 8);
  redRas->fill(kRed);
  TImageWriter::save(red, redRas);

  // "/bin/cp <red.png> <copy.png>": the arguments reach the program
  installExternalProgramRunner();
  TFilePath copy = dir + "copy.png";
  TTile tile     = greenTile();
  compute(tile, TFilePath("/bin/cp"), quoted(red) + " " + quoted(copy));
  EXPECT_TRUE(TFileStatus(copy).doesExist());

  // "/bin/cp <red.png> $out": the program's output comes back into the tile
  TTile out = greenTile();
  compute(out, TFilePath("/bin/cp"), quoted(red) + " $out");
  EXPECT_NE(setExternalProgramRunner(nullptr), nullptr);
  EXPECT_EQ(countColour(out, kRed), 16 * 8);
}
#endif
