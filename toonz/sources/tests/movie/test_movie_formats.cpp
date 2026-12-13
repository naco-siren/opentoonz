// The movie formats written and read through ffmpeg (gif, mp4, webm, apng,
// mov), pinned before step 13d of doc/nexttoonz_core_noqt.md moved them out
// of the image library into ffmpegio, a desktop library whose formats the
// hosts register (initFfmpegIo(), as here).
//
// They exist only where ffmpeg is installed (ThirdParty finds it on the PATH
// or through the ffmpegPath preference); elsewhere, the CI's machines and
// the Linux VM, the tests skip. What they pin:
//   - each format is registered once ffmpeg is found, and a level written
//     to it reads back with its size and, as it is today, its frame count:
//     gif, mp4 and mov read back one frame short (8 written, 7 read; the
//     files hold 8, ffprobe says; known issue 74);
//   - writing the same level twice gives the same frames, and the same
//     bytes but for webm (Matroska writes a random segment UID, 16 bytes at
//     offset 283; the frames are the same), so that a build before 13d and
//     one after can be compared on the same machine (same ffmpeg):
//     NEXTTOONZ_MOVIE_WRITE=<dir> copies each file written to
//     <dir>/level.<ext>; write once with each build, compare the files
//     (webm: ffmpeg -f framemd5).
// The bytes themselves are not pinned in the repository: they depend on the
// ffmpeg version.
//
// A program of its own, which does not load stdfx: ffmpeg's wait runs an
// event loop (ThirdParty::waitAsyncProcess), which delivers the event stdfx
// posts when it is initialised (SCMDelegate, the shader fxs' context), and
// that makes a QOffscreenSurface, which needs a QGuiApplication; the
// toonzlib tests load stdfx and have a QCoreApplication, so this crashed
// there. tcomposer has a QApplication; tconverter does not load stdfx.

#include <gtest/gtest.h>

#include "tnzqt.h"
#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tiio_std.h"
#include "timage_io.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "traster.h"
#include "trasterimage.h"
#include "tsystem.h"

#include "ffmpegio.h"
#include "thirdparty.h"
#include "toonz/preferences.h"

#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

void initImageIo(bool lightVersion = false);

namespace {

QTemporaryDir *g_scratch = nullptr;

TFilePath scratchRoot() {
  return TFilePath(g_scratch->path().toStdWString());
}

TFilePath makeScratchDir(const std::string &name) {
  TFilePath dir = scratchRoot() + "work" + name;
  TSystem::mkDir(dir);
  return dir;
}

const int kFrames = 8, kLx = 160, kLy = 120;

// a gradient with a square moving across it, opaque
TRaster32P frame(int f) {
  TRaster32P ras(kLx, kLy);
  ras->lock();
  for (int y = 0; y < kLy; ++y) {
    TPixel32 *pix = ras->pixels(y);
    for (int x = 0; x < kLx; ++x) {
      bool square = x >= 10 + 15 * f && x < 40 + 15 * f && y >= 40 && y < 70;
      pix[x] = square ? TPixel32(250, 240, 20, 255)
                      : TPixel32(x * 255 / kLx, y * 255 / kLy, 128, 255);
    }
  }
  ras->unlock();
  return ras;
}

std::string readBytes(const TFilePath &p) {
  std::ifstream in(::to_string(p.getWideString()), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

std::vector<TRaster32P> readFrames(const TFilePath &path) {
  std::vector<TRaster32P> out;
  TLevelReaderP reader(path);
  if (!reader) return out;
  TLevelP level = reader->loadInfo();
  if (!level) return out;
  for (auto it = level->begin(); it != level->end(); ++it) {
    TRasterImageP img = reader->getFrameReader(it->first)->load();
    out.push_back(img ? TRaster32P(img->getRaster()) : TRaster32P());
  }
  return out;
}

// Which written frame this is: the square moves 15 pixels a frame; its
// left edge is found on row 55 as the first yellowish pixel (lossy codecs
// blur it a little, so by colour, not exactly).
int whichFrame(const TRaster32P &ras) {
  const TPixel32 *row = ras->pixels(55);
  for (int x = 0; x < ras->getLx(); ++x)
    if (row[x].r > 200 && row[x].g > 190 && row[x].b < 90)
      return (x - 10 + 7) / 15;
  return -1;
}

bool samePixels(const TRaster32P &a, const TRaster32P &b) {
  if (a->getSize() != b->getSize()) return false;
  for (int y = 0; y < a->getLy(); ++y)
    if (memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      return false;
  return true;
}

bool write(const TFilePath &path) {
  TLevelWriterP writer(path);
  if (!writer) return false;
  writer->setFrameRate(24);
  for (int f = 0; f < kFrames; ++f) {
    TRasterImageP img(frame(f));
    img->setDpi(72, 72);
    writer->getFrameWriter(TFrameId(f + 1))->save(img);
  }
  return true;  // ffmpeg runs when the writer goes
}

// ffmpeg found (as the application does at start), and the formats
// registered with it, as the hosts do since step 13d
bool ffmpegReady() {
  static const bool ready = [] {
    ThirdParty::initialize();
    if (!ThirdParty::checkFFmpeg()) return false;
    initFfmpegIo(FfmpegAll);
    return true;
  }();
  return ready;
}

class MovieFormat : public testing::TestWithParam<const char *> {};

}  // namespace

TEST_P(MovieFormat, WritesTheSameBytesAndReadsBack) {
  if (!ffmpegReady()) GTEST_SKIP() << "no ffmpeg on this machine";
  const std::string ext = GetParam();

  std::vector<std::string> writers;
  TLevelWriter::getSupportedFormats(writers, false);
  bool registered = false;
  for (const std::string &w : writers) registered |= (w == ext);
  ASSERT_TRUE(registered) << ext << " is not registered with ffmpeg found";

  TFilePath dir = makeScratchDir("movie_" + ext);
  TFilePath a = dir + ("a." + ext), b = dir + ("b." + ext);
  ASSERT_TRUE(write(a));
  ASSERT_TRUE(write(b));
  std::string bytesA = readBytes(a), bytesB = readBytes(b);
  ASSERT_FALSE(bytesA.empty()) << "ffmpeg wrote nothing";
  if (ext != "webm")  // a random segment UID
    EXPECT_TRUE(bytesA == bytesB)
        << "two writes differ: " << bytesA.size() << " and " << bytesB.size()
        << " bytes";

  if (const char *out = getenv("NEXTTOONZ_MOVIE_WRITE")) {
    std::ofstream(std::string(out) + "/level." + ext, std::ios::binary)
        << bytesA;
  }

  std::vector<TRaster32P> framesA = readFrames(a), framesB = readFrames(b);
  // as it is today (known issue 74): gif, mp4 and mov one frame short
  const bool short1 = ext == "gif" || ext == "mp4" || ext == "mov";
  EXPECT_EQ(int(framesA.size()), short1 ? kFrames - 1 : kFrames);
  // and the one missing is the last: what is read is frames 1 to 7, in order
  for (size_t i = 0; i < framesA.size(); ++i)
    if (framesA[i]) EXPECT_EQ(whichFrame(framesA[i]), int(i)) << "frame " << i;
  ASSERT_EQ(framesA.size(), framesB.size());
  for (size_t i = 0; i < framesA.size(); ++i) {
    SCOPED_TRACE("frame " + std::to_string(i + 1));
    ASSERT_TRUE(framesA[i] && framesB[i]);
    EXPECT_EQ(framesA[i]->getSize(), TDimension(kLx, kLy));
    EXPECT_TRUE(samePixels(framesA[i], framesB[i]));
  }
}

INSTANTIATE_TEST_SUITE_P(Ffmpeg, MovieFormat,
                         testing::Values("gif", "mp4", "webm", "apng", "mov"));

// A scratch copy of stuff/ as TOONZROOT (Preferences writes the ffmpeg path
// found into it), the image formats, Preferences: as the toonzlib tests, but
// without stdfx (see the top of the file).
int main(int argc, char **argv) {
  TnzQt::installServices();
  ::testing::InitGoogleTest(&argc, argv);
  QCoreApplication app(argc, argv);
  QTemporaryDir scratch(QDir::tempPath() + "/nexttoonz_movie_tests-XXXXXX");
  g_scratch = &scratch;

  const TFilePath stuffSource(
      QString::fromUtf8(NEXTTOONZ_STUFF_DIR).toStdWString());
  const TFilePath stuff = scratchRoot() + "stuff";
  TSystem::mkDir(stuff);
  for (const char *d : {"config", "profiles"})
    TSystem::copyDir(stuff + d, stuffSource + d);
  TSystem::mkDir(stuff + "projects");
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setApplicationFileName(argv[0]);
  TEnv::setStuffDir(stuff);
  Tiio::defineStd();
  initImageIo();
  Preferences::instance();

  const int result = RUN_ALL_TESTS();
  g_scratch = nullptr;
  return result;
}
