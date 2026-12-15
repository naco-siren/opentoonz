// The image formats of the image library and tnzcore, read and written
// (step 14 of doc/nexttoonz_core_noqt.md). Written in 14a, before any of
// their code changes, in the toonzlib tests of the build with Qt (whose
// main() registers the formats as the programs do); 14e builds the same
// file into the core tests without Qt and runs it in the iPad simulator
// (all but the sprite sheet, which is not there; tzm since step 20b).
//
// What is checked:
// - Reading the files in core/data/image_formats/, made by Pillow and by
//   hand (gen_image_format_fixtures.py), not by OpenToonz: the pixels the
//   readers give.
// - Writing with every writer, through its properties as the format
//   settings set them, and reading back: the pixels read back, and the
//   bytes of the file where they do not depend on a third-party library
//   (tga, sgi, bmp, svg, tzm, the sprite sheet's text). The bytes of the
//   files libpng, libtiff, libjpeg, zlib and Qt write are compared before
//   and after each step on one machine (A/B), not here: they change with
//   the version of the library.
// - jpg is lossy: its pixels are compared with the pattern within a
//   tolerance, which the decoders of every platform meet.
//
// NEXTTOONZ_PRINT_HASHES=1 prints every checksum as a line of the table
// (test_image_formats_hashes.inc).

#include "core_test_formats.h"
#include <gtest/gtest.h>

#include "tnzimage.h"

#include "timage_io.h"
#include "timageinfo.h"
#include "tiio.h"
#include "tiio_std.h"
#include "tlevel_io.h"
#include "tfilepath.h"
#include "tmeshimage.h"
#include "tmetaimage.h"
#include "tpalette.h"
#include "tproperty.h"
#include "traster.h"
#include "trastercm.h"
#include "trasterimage.h"
#include "tsimplecolorstyles.h"
#include "tstroke.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#ifndef NEXTTOONZ_CORE_DATA_DIR
#error "NEXTTOONZ_CORE_DATA_DIR: the pinned data of the core tests"
#endif
#ifndef NEXTTOONZ_FIXTURE_DIR
#error "NEXTTOONZ_FIXTURE_DIR: the reference project, for a pli to write as svg"
#endif

namespace {

// FNV-1a, 64 bits
struct Hash {
  unsigned long long h = 1469598103934665603ULL;
  void bytes(const void *p, size_t n) {
    const unsigned char *c = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i) h = (h ^ c[i]) * 1099511628211ULL;
  }
  void integer(long long v) { bytes(&v, sizeof v); }
  void text(const std::string &s) {
    integer((long long)s.size());
    bytes(s.data(), s.size());
  }
  // rounded, so that the last bits of a computation do not count
  void coordinate(double v) { integer((long long)std::llround(v * 1000.0)); }
};

// Any raster: its kind (pixel size), size and pixels, row by row.
unsigned long long rasterHash(const TRasterP &ras) {
  Hash h;
  if (!ras) return 0;
  h.integer(ras->getPixelSize());
  h.integer(ras->getLx());
  h.integer(ras->getLy());
  ras->lock();
  const int row = ras->getLx() * ras->getPixelSize();
  for (int y = 0; y < ras->getLy(); ++y)
    h.bytes(ras->getRawData() + (size_t)y * ras->getWrap() * ras->getPixelSize(),
            row);
  ras->unlock();
  return h.h;
}

std::string readFile(const TFilePath &fp);

// The bytes of a file. (An sgi file's header had the writer's own in-memory
// fields from byte 108 on, which changed from run to run, and were left out
// here: known issue 78. They are zeros now, and the checksums the same.)
unsigned long long fileHash(const TFilePath &fp) {
  std::string bytes = readFile(fp);
  if (bytes.empty()) return 0;
  Hash h;
  h.bytes(bytes.data(), bytes.size());
  return h.h;
}

std::string readFile(const TFilePath &fp) {
  std::string s;
  FILE *f = std::fopen(::to_string(fp.getWideString()).c_str(), "rb");
  if (!f) return s;
  char buf[65536];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  std::fclose(f);
  return s;
}

const std::map<std::string, unsigned long long> kExpected = {
#include "test_image_formats_hashes.inc"
};

// arm64 (an arm64 Mac, the iPad and its simulator on one): the compilers
// fuse a * b + c there (FMA), and the stroke outlines of the svg writer get
// two zero-length segments more, where an outline closes ("Q x,0.0,x,0.0";
// every other number the same; known issue 90). Those files' bytes alone
// differ; everything else, the svg centre lines included, is the table
// above on arm64 too. Reproduced on x86_64 with -mfma -ffp-contract=on,
// which gives these very checksums.
const std::map<std::string, unsigned long long> kExpectedArm64 = {
    {"svg/write outline_high.0001.svg", 0xdafb36fca7649207ULL},
    {"svg/write outline_high.0002.svg", 0x16ec8d11094efa88ULL},
    {"svg/write outline_low.0001.svg", 0x03773aabfd36bb6bULL},
    {"svg/write outline_low.0002.svg", 0xa3e7f629dd8c7b73ULL},
};

void expectHash(const std::string &name, unsigned long long actual) {
  if (std::getenv("NEXTTOONZ_PRINT_HASHES"))
    std::printf("    {\"%s\", 0x%016llxULL},\n", name.c_str(), actual);
  if (const char *file = std::getenv("NEXTTOONZ_HASHES_FILE"))
    if (FILE *f = std::fopen(file, "a")) {
      std::fprintf(f, "    {\"%s\", 0x%016llxULL},\n", name.c_str(), actual);
      std::fclose(f);
    }
  auto it = kExpected.find(name);
#if defined(__aarch64__) || defined(__arm64__)
  if (kExpectedArm64.count(name)) it = kExpectedArm64.find(name);
#endif
  if (it == kExpected.end()) {
    ADD_FAILURE() << "no checksum for " << name << ": 0x" << std::hex
                  << actual;
    return;
  }
  EXPECT_EQ(it->second, actual) << name << ": 0x" << std::hex << actual;
}

TFilePath dataDir() {
  return TFilePath(::to_wstring(NEXTTOONZ_CORE_DATA_DIR)) + "image_formats";
}

TFilePath scratch(const std::string &name) {
  TFilePath dir =
      TSystem::getTempDir() + ("nexttoonz_image_formats_" + name);
  if (TFileStatus(dir).doesExist()) TSystem::rmDirTree(dir);
  TSystem::mkDir(dir);
  return dir;
}

// The pattern of gen_image_format_fixtures.py, 37 x 23, not premultiplied.
const int kW = 37, kH = 23;

TPixel32 pattern(int x, int y) {
  TPixel32 p;
  p.r = (x * 13 + y * 7) & 255;
  p.g = ((x * 5) ^ (y * 11)) & 255;
  p.b = ((x + y * 3) * 2) & 255;
  p.m = (x * 31 + y * 23) & 255;
  if (x < 4)
    p.m = 0;
  else if (x >= kW - 4)
    p.m = 255;
  return p;
}

// The pattern as a raster of the core: premultiplied, the bottom row first
// (Pillow's first row is the top one).
TRaster32P patternRaster() {
  TRaster32P ras(kW, kH);
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      TPixel32 p = pattern(x, kH - 1 - y), &q = ras->pixels(y)[x];
      q.r = p.r * p.m / 255;
      q.g = p.g * p.m / 255;
      q.b = p.b * p.m / 255;
      q.m = p.m;
    }
  return ras;
}

TRasterP loadRaster(const TFilePath &fp, bool expectOne = true) {
  TImageP img;
  try {
    TImageReader::load(fp, img);
  } catch (TException &e) {
    ADD_FAILURE() << ::to_string(fp.getWideString()) << ": "
                  << ::to_string(e.getMessage());
    return TRasterP();
  }
  if (TRasterImageP ri = img) return ri->getRaster();
  if (TToonzImageP ti = img) return ti->getRaster();
  if (expectOne)
    ADD_FAILURE() << ::to_string(fp.getWideString()) << ": not a raster";
  return TRasterP();
}

// What the reader says about the file, in a line.
std::string infoLine(const TFilePath &fp) {
  TImageReaderP r(fp);
  const TImageInfo *info = r ? r->getImageInfo() : nullptr;
  if (!info) return "no info";
  char buf[160];
  std::snprintf(buf, sizeof buf, "%dx%d bps %d spp %d dpi %.2f %.2f",
                info->m_lx, info->m_ly, info->m_bitsPerSample,
                info->m_samplePerPixel, info->m_dpix, info->m_dpiy);
  return buf;
}

// Sets a property of a writer's properties: an enum by its value, a bool
// by "true"/"false", a number by its text.
void set(TPropertyGroup *props, const std::string &name,
         const std::wstring &value) {
  TProperty *p = props->getProperty(name);
  ASSERT_NE(p, nullptr) << name;
  if (TEnumProperty *e = dynamic_cast<TEnumProperty *>(p)) {
    ASSERT_TRUE(e->isValue(value)) << name;
    e->setValue(value);
  } else if (TBoolProperty *b = dynamic_cast<TBoolProperty *>(p))
    b->setValue(value == L"true");
  else if (TIntProperty *i = dynamic_cast<TIntProperty *>(p))
    i->setValue(std::stoi(value));
  else if (TDoubleProperty *d = dynamic_cast<TDoubleProperty *>(p))
    d->setValue(std::stod(value));
  else
    FAIL() << name << ": not a property this test sets";
}

typedef std::vector<std::pair<std::string, std::wstring>> Settings;

// Writes `img` as one picture with the format's properties set to
// `settings`.
void writePicture(const TFilePath &fp, const TImageP &img,
                  const Settings &settings) {
  std::unique_ptr<TPropertyGroup> props(
      Tiio::makeWriterProperties(fp.getType()));
  if (!settings.empty()) ASSERT_TRUE(props) << fp.getType();
  for (const auto &s : settings) set(props.get(), s.first, s.second);
  TImageWriterP w(fp);
  ASSERT_TRUE(w);
  if (props) w->setProperties(props.get());
  w->save(img);
}

class ImageFormats : public ::testing::Test {
protected:
  // What a format without alpha is written over: the hosts' Preferences
  // set it (the raster background colour, white unless changed); the core
  // without them leaves it black.
  void SetUp() override {
    m_background = TImageWriter::getBackgroundColor();
    TImageWriter::setBackgroundColor(TPixel32::White);
  }
  void TearDown() override { TImageWriter::setBackgroundColor(m_background); }
  TPixel32 m_background;

  static void SetUpTestSuite() {
    // (the toonzlib tests of the build with Qt have registered them in
    // their main(), as the programs do)
    ensureStdFormatsWithoutQt();
  }
};

}  // namespace

//-----------------------------------------------------------------------------
// Reading files the formats' own libraries or Pillow wrote

TEST_F(ImageFormats, FilesAreReadTheSame) {
  const char *files[] = {
      "png_rgba8.png",    "png_rgb8.png",         "png_grey8.png",
      "png_greyalpha8.png", "png_palette.png",    "png_grey16.png",
      "tga_rgb.tga",      "tga_rgba_rle.tga",     "tga_grey.tga",
      "sgi_rgb.sgi",      "sgi_rgba.rgb",         "sgi_grey.sgi",
      "tif_rgba_lzw.tif", "tif_rgb_none.tif",     "tif_rgb_packbits.tif",
      "tif_rgb_deflate.tif", "tif_grey.tif",      "tif_bw.tif",
      "bmp_rgb.bmp",      "bmp_grey.bmp",
  };
  for (const char *name : files) {
    SCOPED_TRACE(name);
    const TFilePath fp = dataDir() + name;
    ASSERT_TRUE(TFileStatus(fp).doesExist());
    Hash h;
    h.text(infoLine(fp));
    h.integer((long long)rasterHash(loadRaster(fp)));
    if (std::getenv("NEXTTOONZ_PRINT_HASHES"))
      std::printf("    // %s: %s\n", name, infoLine(fp).c_str());
    expectHash(std::string("read/") + name, h.h);
  }
}

// The straight (not premultiplied) pattern in the pixels a reader gave for
// an opaque picture of it: the largest difference of a channel.
int largestDifference(const TRasterP &ras, bool grey) {
  TRaster32P r32 = ras;
  if (!r32) return 256;
  int worst = 0;
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      TPixel32 want = pattern(x, kH - 1 - y), got = r32->pixels(y)[x];
      if (grey) {
        // Pillow's L: (r * 299 + g * 587 + b * 114) / 1000, rounded
        int l = (want.r * 299 + want.g * 587 + want.b * 114 + 500) / 1000;
        want.r = want.g = want.b = l;
      }
      worst = std::max({worst, std::abs(want.r - got.r),
                        std::abs(want.g - got.g), std::abs(want.b - got.b)});
      if (got.m != 255) return 256;
    }
  return worst;
}

// Known issue 79: Pillow leaves the bits per sample and the samples per
// pixel out of a black and white tif, and the samples per pixel out of a
// grey one (TIFF's default, 1). The reader took them for 0: the black and
// white one read as no picture, and the grey one as 0 samples a pixel.
// Both are read as Pillow wrote them: grey levels of the pattern (Pillow's
// fixed point: (r * 19595 + g * 38470 + b * 7471 + 0x8000) >> 16), black
// and white where that level is below 128 or not, opaque.
TEST_F(ImageFormats, TifsWithoutTheSampleTagsAreReadAsWritten) {
  for (const bool bw : {false, true}) {
    const TFilePath fp = dataDir() + (bw ? "tif_bw.tif" : "tif_grey.tif");
    SCOPED_TRACE(::to_string(fp.getWideString()));
    EXPECT_EQ(infoLine(fp), bw ? "37x23 bps 1 spp 1 dpi 0.00 0.00"
                               : "37x23 bps 8 spp 1 dpi 0.00 0.00");
    // (a grey raster, as for the other grey formats; the black and white
    // one comes as 32 bits)
    TRasterP ras = loadRaster(fp);
    ASSERT_TRUE(ras);
    ASSERT_EQ(ras->getSize(), TDimension(kW, kH));
    TRaster32P r32 = ras;
    TRasterGR8P r8 = ras;
    ASSERT_TRUE(r32 || r8);
    int wrong = 0;
    for (int y = 0; y < kH; ++y)
      for (int x = 0; x < kW; ++x) {
        const TPixel32 p = pattern(x, kH - 1 - y);
        int l = (p.r * 19595 + p.g * 38470 + p.b * 7471 + 0x8000) >> 16;
        if (bw) l = l >= 128 ? 255 : 0;
        const TPixel32 got =
            r32 ? r32->pixels(y)[x]
                : TPixel32(r8->pixels(y)[x].value, r8->pixels(y)[x].value,
                           r8->pixels(y)[x].value, 255);
        if (got != TPixel32(l, l, l, 255)) ++wrong;
      }
    EXPECT_EQ(wrong, 0);
  }
}

TEST_F(ImageFormats, JpgIsReadWithinATolerance) {
  // quality 95, no chroma subsampling: libjpeg 9 and libjpeg-turbo both
  // give a few levels at most
  TRasterP rgb = loadRaster(dataDir() + "jpg_rgb.jpg");
  EXPECT_LE(largestDifference(rgb, false), 24);
  TRasterP grey = loadRaster(dataDir() + "jpg_grey.jpg");
  EXPECT_LE(largestDifference(grey, true), 12);
  EXPECT_EQ(infoLine(dataDir() + "jpg_rgb.jpg"),
            "37x23 bps 8 spp 3 dpi 72.00 72.00");
}

//-----------------------------------------------------------------------------
// Writing and reading back

namespace {

struct WriteCase {
  std::string file;  // name, with the extension
  Settings settings;
  bool portableBytes;  // the bytes depend on no third-party library
};

void writeAndReadBack(const std::vector<WriteCase> &cases,
                      const TImageP &img, const std::string &dirName) {
  const TFilePath dir = scratch(dirName);
  for (const WriteCase &c : cases) {
    SCOPED_TRACE(c.file);
    const TFilePath fp = dir + c.file;
    try {
      writePicture(fp, img, c.settings);
    } catch (TException &e) {
      ADD_FAILURE() << ::to_string(e.getMessage());
      continue;
    }
    ASSERT_TRUE(TFileStatus(fp).doesExist());
    Hash h;
    h.text(infoLine(fp));
    h.integer((long long)rasterHash(loadRaster(fp)));
    expectHash("write/" + c.file + "/read back", h.h);
    if (c.portableBytes) expectHash("write/" + c.file + "/bytes", fileHash(fp));
  }
}

}  // namespace

TEST_F(ImageFormats, RastersAreWrittenAndReadBackTheSame) {
  TRasterImageP img(patternRaster());
  img->setDpi(150, 150);
  std::vector<WriteCase> cases = {
      {"alpha.png", {{"Alpha Channel", L"true"}}, false},
      {"noalpha.png", {{"Alpha Channel", L"false"}}, false},

      {"24.tga", {{"Bits Per Pixel", L"24 bits"}, {"Compression", L"false"}}, true},
      {"24rle.tga", {{"Bits Per Pixel", L"24 bits"}, {"Compression", L"true"}}, true},
      {"32.tga", {{"Bits Per Pixel", L"32 bits"}, {"Compression", L"false"}}, true},
      {"32rle.tga", {{"Bits Per Pixel", L"32 bits"}, {"Compression", L"true"}}, true},

      {"24.sgi", {{"Bits Per Pixel", L"24 bits"}, {"RLE-Compressed", L"false"}, {"Endianness", L"Big Endian"}}, true},
      {"32.sgi", {{"Bits Per Pixel", L"32 bits"}, {"RLE-Compressed", L"false"}, {"Endianness", L"Big Endian"}}, true},
      {"32rle.sgi", {{"Bits Per Pixel", L"32 bits"}, {"RLE-Compressed", L"true"}, {"Endianness", L"Big Endian"}}, true},
      {"32le.rgb", {{"Bits Per Pixel", L"32 bits"}, {"RLE-Compressed", L"false"}, {"Endianness", L"Little Endian"}}, true},
      {"48.sgi", {{"Bits Per Pixel", L"48 bits"}, {"RLE-Compressed", L"false"}, {"Endianness", L"Big Endian"}}, true},
      {"64rle.sgi", {{"Bits Per Pixel", L"64 bits"}, {"RLE-Compressed", L"true"}, {"Endianness", L"Big Endian"}}, true},
      {"8.sgi", {{"Bits Per Pixel", L"8 bits (Greyscale)"}, {"RLE-Compressed", L"false"}, {"Endianness", L"Big Endian"}}, true},

      {"32lzw.tif", {{"Bits Per Pixel", L"32(RGBM)"}, {"Compression Type", L"Lempel-Ziv and Welch encoding"}, {"Byte Ordering", L"Mac"}}, false},
      {"24none.tif", {{"Bits Per Pixel", L"24(RGB)"}, {"Compression Type", L"None"}, {"Byte Ordering", L"IBM PC"}}, false},
      {"48lzw.tif", {{"Bits Per Pixel", L"48(RGB)"}, {"Compression Type", L"Lempel-Ziv and Welch encoding"}, {"Byte Ordering", L"Mac"}}, false},
      {"64none.tif", {{"Bits Per Pixel", L"64(RGBM)"}, {"Compression Type", L"None"}, {"Byte Ordering", L"Mac"}}, false},
      {"8packbits.tif", {{"Bits Per Pixel", L" 8(GREYTONES)"}, {"Compression Type", L"Macintosh Run-length encoding"}, {"Byte Ordering", L"Mac"}}, false},
      {"1none.tif", {{"Bits Per Pixel", L" 1(BW)"}, {"Compression Type", L"None"}, {"Byte Ordering", L"Mac"}}, false},
      {"32bottomleft.tif", {{"Bits Per Pixel", L"32(RGBM)"}, {"Compression Type", L"Lempel-Ziv and Welch encoding"}, {"Orientation", L"Bottom Left"}}, false},

      {"rgbahalf.exr", {{"Bits Per Pixel", L"128(RGBA)_HF"}, {"Compression Type", L"None"}, {"Storage Type", L"Store Image as Scanlines"}}, true},
      {"rgbfloat.exr", {{"Bits Per Pixel", L"96(RGB)_F"}, {"Compression Type", L"None"}, {"Storage Type", L"Store Image as Scanlines"}}, true},
      {"rgbafloatrle.exr", {{"Bits Per Pixel", L"128(RGBA)_F"}, {"Compression Type", L"RLE"}, {"Storage Type", L"Store Image as Tiles"}}, true},
      // PIZ: tinyexr's encoder shifted negative numbers, undefined behaviour
      // that UBSan stops at (known issue 82). Its bytes are the C++ standard
      // library's: the Huffman table is built with std::make_heap() over the
      // frequencies alone, and equal ones come out in the library's order
      // (libc++ and libstdc++ differ); the pixels read back are the same.
      {"rgbahalfpiz.exr", {{"Bits Per Pixel", L"128(RGBA)_HF"}, {"Compression Type", L"PIZ"}, {"Storage Type", L"Store Image as Scanlines"}}, false},
      {"rgbahalfgamma1.exr", {{"Bits Per Pixel", L"128(RGBA)_HF"}, {"Compression Type", L"None"}, {"Storage Type", L"Store Image as Scanlines"}, {"Color Space Gamma", L"1.0"}}, true},
      {"rgbahalfzip.exr", {{"Bits Per Pixel", L"128(RGBA)_HF"}, {"Compression Type", L"ZIP"}, {"Storage Type", L"Store Image as Scanlines"}}, false},

      {"24.bmp", {{"Bits Per Pixel", L"24 bits"}}, true},
      {"8.bmp", {{"Bits Per Pixel", L"8 bits (Greyscale)"}}, true},
  };
  writeAndReadBack(cases, img, "rasters");
}

// Known issue 77: tga's "16 bits" crashed in TImageWriter::save. They are
// 5 bits a channel and no alpha.
TEST_F(ImageFormats, TgaOf16BitsIsWritten) {
  TRaster32P pattern = patternRaster();
  TRasterImageP img(pattern);
  const TFilePath dir = scratch("tga16");
  for (const wchar_t *compression : {L"false", L"true"}) {
    const TFilePath fp =
        dir + (std::string("16") + (compression[0] == L't' ? "rle" : "") +
               ".tga");
    SCOPED_TRACE(fp.getLevelName());
    writePicture(fp, img,
                 {{"Bits Per Pixel", L"16 bits"}, {"Compression", compression}});
    if (compression[0] == L'f')
      EXPECT_EQ(readFile(fp).size(), size_t(18 + 2 * kW * kH));
    TRaster32P back = loadRaster(fp);
    ASSERT_TRUE(back);
    ASSERT_EQ(back->getSize(), pattern->getSize());
    for (int y = 0; y < kH; ++y)
      for (int x = 0; x < kW; ++x) {
        const TPixel32 a = pattern->pixels(y)[x], b = back->pixels(y)[x];
        ASSERT_EQ(a.r >> 3, b.r >> 3) << x << "," << y;
        ASSERT_EQ(a.g >> 3, b.g >> 3) << x << "," << y;
        ASSERT_EQ(a.b >> 3, b.b >> 3) << x << "," << y;
      }
  }
}

TEST_F(ImageFormats, JpgIsWrittenAndReadBackWithinATolerance) {
  const TFilePath dir = scratch("jpg");
  // opaque, as jpg is
  TRaster32P ras(kW, kH);
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      ras->pixels(y)[x]   = pattern(x, kH - 1 - y);
      ras->pixels(y)[x].m = 255;
    }
  for (int quality : {100, 90}) {
    SCOPED_TRACE(quality);
    const TFilePath fp = dir + ("q" + std::to_string(quality) + ".jpg");
    writePicture(fp, TRasterImageP(ras),
                 {{"Quality", std::to_wstring(quality)}, {"Smoothing", L"0"}});
    EXPECT_LE(largestDifference(loadRaster(fp), false),
              quality == 100 ? 16 : 48);
  }
}

// Toonz 4's formats (tzp, tzu, tzi, plt) are read only: their writers are
// assert(0), and the repository has no file of them. Not covered here.

// 1-bit tif (" 1(BW)"; the writer always compresses it as CCITT G4): a
// width that is not a multiple of 8 and one that is. Before known issue 80
// was fixed the writer read past the end of every row to fill the last
// byte's padding bits; G4 codes the image's width only, so the file came
// out the same: these bytes are those of the writer before and after the
// fix.
TEST_F(ImageFormats, OneBitTifIsWrittenTheSame) {
  const TFilePath dir = scratch("tif1");
  for (int width : {37, 40}) {
    SCOPED_TRACE(width);
    TRaster32P ras(width, kH);
    for (int y = 0; y < kH; ++y)
      for (int x = 0; x < width; ++x) {
        TPixel32 p = pattern(x % kW, kH - 1 - y);
        ras->pixels(y)[x] = TPixel32(p.r, p.g, p.b, 255);
      }
    const std::string name = "bw" + std::to_string(width) + ".tif";
    const TFilePath fp     = dir + name;
    writePicture(fp, TRasterImageP(ras), {{"Bits Per Pixel", L" 1(BW)"}});
    expectHash("write/" + name + "/bytes", fileHash(fp));
    expectHash("write/" + name + "/read back", rasterHash(loadRaster(fp)));
  }
}

// A tlv's creator: 40 bytes after the version, made by QString::toLatin1()
// until step 14c and the same since (one byte per UTF-16 code unit, '?' for
// one that is not Latin-1), read back as UTF-8 (the lone 0xe9 is not, and
// becomes U+FFFD, as QString::fromUtf8 made it).
TEST_F(ImageFormats, TheTlvCreatorIsStoredAsBefore) {
  const TFilePath fp = scratch("tlv_creator") + "creator.tlv";
  {
    TRasterCM32P ras(8, 6);
    ras->fill(TPixelCM32(1, 2, 128));
    TLevelWriterP lw(fp);
    lw->setCreatorW(L"caf\u00e9 \u65e5\u672c \U0001F600");
    TPaletteP palette = new TPalette();
    lw->setPalette(palette.getPointer());
    lw->getFrameWriter(TFrameId(1))->save(TToonzImageP(ras, ras->getBounds()));
  }
  const std::string bytes = readFile(fp);
  ASSERT_GE(bytes.size(), 48u);
  EXPECT_EQ(bytes.substr(0, 8), "TLV14B1a");  // (no frame letters)
  EXPECT_EQ(bytes.substr(8, 10), "caf\xe9 ?? ??");
  EXPECT_EQ(bytes.substr(18, 30), std::string(30, '\0'));
  TLevelReaderP lr(fp);
  TLevelP level = lr->loadInfo();
  ASSERT_TRUE(level);
  EXPECT_EQ(lr->getCreatorW(), L"caf\ufffd ?? ??");
}

//-----------------------------------------------------------------------------
// psd: the merged picture, the layers as frames, a layer by its name

namespace {

unsigned long long psdLevelHash(const TFilePath &fp) {
  Hash h;
  TLevelReaderP lr(fp);
  TLevelP level = lr->loadInfo();
  if (!level) return 0;
  h.text(level->getName());
  for (TLevel::Iterator it = level->begin(); it != level->end(); ++it) {
    h.text(it->first.expand());
    TRasterImageP ri = lr->getFrameReader(it->first)->load();
    h.integer(ri ? (long long)rasterHash(ri->getRaster()) : 0);
  }
  return h.h;
}

}  // namespace

TEST_F(ImageFormats, PsdIsReadTheSame) {
  const TFilePath dir = dataDir();
  struct Case {
    std::string key;
    std::wstring file;
  } cases[] = {
      {"merged", L"psd_layers.psd"},
      {"frames", L"psd_layers#frames.psd"},
      {"layer bg", L"psd_layers#bg.psd"},
      {"layer line", L"psd_layers#line.psd"},
      // the names are looked up in Shift-JIS (decision Q14-C)
      {"layer kyara", L"psd_layers#キャラ.psd"},
      {"layer hyou-so", L"psd_layers#表ソ.psd"},
  };
  for (const Case &c : cases) {
    SCOPED_TRACE(c.key);
    try {
      expectHash("psd/" + c.key, psdLevelHash(dir + c.file));
    } catch (TException &e) {
      ADD_FAILURE() << ::to_string(e.getMessage());
    }
  }
  TLevelReaderP lr(dir + "psd_layers.psd");
  const TImageInfo *info = lr->getImageInfo();
  ASSERT_NE(info, nullptr);
  EXPECT_EQ(info->m_lx, 64);
  EXPECT_EQ(info->m_ly, 48);
  EXPECT_EQ(info->m_dpix, 72.0);
  EXPECT_EQ(info->m_dpiy, 72.0);
}

// A layer the file does not have is refused with an exception.
TEST_F(ImageFormats, PsdRefusesALayerItDoesNotHave) {
  std::string message;
  try {
    psdLevelHash(dataDir() + L"psd_layers#nosuchlayer.psd");
  } catch (TException &e) {
    message = ::to_string(e.getMessage());
  }
  // "<the path>: Layer ID not exists"
  const std::string tail = ": Layer ID not exists";
  ASSERT_GE(message.size(), tail.size()) << message;
  EXPECT_EQ(message.substr(message.size() - tail.size()), tail);
}

//-----------------------------------------------------------------------------
// svg: read through nanosvg, written by the svg writer

namespace {

unsigned long long vectorHash(const TVectorImageP &vi) {
  Hash h;
  h.integer(vi->getStrokeCount());
  for (UINT i = 0; i < vi->getStrokeCount(); ++i) {
    const TStroke *s = vi->getStroke(i);
    h.integer(s->getStyle());
    h.integer(s->isSelfLoop());
    h.integer(s->getControlPointCount());
    for (int j = 0; j < s->getControlPointCount(); ++j) {
      TThickPoint p = s->getControlPoint(j);
      h.coordinate(p.x);
      h.coordinate(p.y);
      h.coordinate(p.thick);
    }
  }
  h.integer(vi->getRegionCount());
  if (TPalette *plt = vi->getPalette())
    for (int i = 0; i < plt->getStyleCount(); ++i) {
      TPixel32 c = plt->getStyle(i)->getMainColor();
      h.integer((c.r << 24) | (c.g << 16) | (c.b << 8) | c.m);
    }
  return h.h;
}

TVectorImageP loadVector(const TFilePath &fp) {
  TLevelReaderP lr(fp);
  TLevelP level = lr->loadInfo();
  if (!level || level->begin() == level->end()) return TVectorImageP();
  TVectorImageP vi = lr->getFrameReader(level->begin()->first)->load();
  if (vi && !vi->getPalette()) vi->setPalette(level->getPalette());
  return vi;
}

}  // namespace

TEST_F(ImageFormats, SvgIsReadTheSame) {
  TVectorImageP vi = loadVector(dataDir() + "svg_shapes.svg");
  ASSERT_TRUE(vi);
  EXPECT_GT(vi->getStrokeCount(), 0u);
  expectHash("svg/read svg_shapes", vectorHash(vi));
}

// Only the outline svg files have an arm64 checksum of their own.
TEST(ImageFormatChecksums, OnlyTheOutlineSvgFilesDifferOnArm64) {
  for (const auto &e : kExpectedArm64) {
    EXPECT_EQ(e.first.rfind("svg/write outline_", 0), 0u) << e.first;
    EXPECT_TRUE(kExpected.count(e.first)) << e.first;
    EXPECT_NE(kExpected.at(e.first), e.second) << e.first;
  }
  EXPECT_EQ(kExpectedArm64.size(), 4u);
}

// The svg writer prints the coordinates with one decimal, through Qt's
// QTextStream until step 14c; these bytes are what a replacement has to
// give. A pli of the reference project, centre lines and outlines.
TEST_F(ImageFormats, SvgIsWrittenTheSame) {
  const TFilePath pli = TFilePath(::to_wstring(NEXTTOONZ_FIXTURE_DIR)) +
                        "drawings" + "vec_circle.pli";
  TLevelReaderP lr(pli);
  TLevelP level = lr->loadInfo();
  ASSERT_TRUE(level);
  const TFilePath dir = scratch("svg");
  struct Case {
    std::string file;
    Settings settings;
  } cases[] = {
      {"centerline.svg", {{"Stroke Mode", L"Centerline"}}},
      {"outline_high.svg", {{"Stroke Mode", L"Outline"}, {"Outline Quality", L"High"}}},
      {"outline_low.svg", {{"Stroke Mode", L"Outline"}, {"Outline Quality", L"Low"}}},
  };
  for (const Case &c : cases) {
    SCOPED_TRACE(c.file);
    std::unique_ptr<TPropertyGroup> props(Tiio::makeWriterProperties("svg"));
    ASSERT_TRUE(props);
    for (const auto &s : c.settings) set(props.get(), s.first, s.second);
    const TFilePath fp = dir + c.file;
    {
      TLevelWriterP lw(fp, props.get());  // (it clones them)
      lw->setPalette(level->getPalette());
      // two frames: the svg writer writes one file per frame
      int n = 0;
      for (TLevel::Iterator it = level->begin(); it != level->end() && n < 2;
           ++it, ++n) {
        // the writer takes the palette from the image, as the level
        // export gives it
        TVectorImageP vi = lr->getFrameReader(it->first)->load();
        ASSERT_TRUE(vi);
        vi->setPalette(level->getPalette());
        lw->getFrameWriter(it->first)->save(vi);
      }
    }
    TFilePathSet written = TSystem::readDirectory(dir, false, true);
    std::vector<std::string> names;
    for (const TFilePath &w : written) {
      const std::string name = ::to_string(w.withoutParentDir().getWideString());
      if (name.rfind(c.file.substr(0, c.file.size() - 4), 0) == 0)
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    ASSERT_EQ(names.size(), 2u);
    for (const std::string &name : names) {
      SCOPED_TRACE(name);
      expectHash("svg/write " + name, fileHash(dir + name));
      TVectorImageP back = loadVector(dir + name);
      ASSERT_TRUE(back);
      EXPECT_GT(back->getStrokeCount(), 0u);
    }
  }
}

//-----------------------------------------------------------------------------
// The sprite sheet: pictures of a level put side by side, and a text file.
// A desktop format since step 14d (ffmpegio, initSpriteSheetIo(): it draws
// with QPainter), so in the build with Qt only (known issue 86).

#ifdef QT_CORE_LIB

namespace {

// Frame i: the pattern in a box that moves, the rest transparent.
TRaster32P spriteFrame(int i) {
  TRaster32P ras(40, 30);
  ras->clear();
  TRaster32P p = patternRaster();
  for (int y = 0; y < 12; ++y)
    for (int x = 0; x < 16; ++x)
      ras->pixels(5 + y + i)[3 + x + 2 * i] = p->pixels(y + 5)[x + 10];
  return ras;
}

}  // namespace

TEST_F(ImageFormats, SpriteSheetsAreWrittenTheSame) {
  struct Case {
    std::string name;
    Settings settings;
    std::vector<std::string> pictures;  // the pngs it writes
  } cases[] = {
      {"grid", {{"Format", L"Grid"}, {"Top Padding", L"2"}, {"Left Padding", L"3"}, {"Right Padding", L"1"}, {"Bottom Padding", L"4"}, {"Trim Empty Space", L"true"}}, {"grid.png"}},
      {"vertical_half", {{"Format", L"Vertical"}, {"Scale", L"50"}, {"Trim Empty Space", L"true"}}, {"vertical_half.png"}},
      {"horizontal_untrimmed", {{"Format", L"Horizontal"}, {"Trim Empty Space", L"false"}}, {"horizontal_untrimmed.png"}},
      {"individual", {{"Format", L"Individual"}, {"Scale", L"75"}}, {"individual_0.png", "individual_1.png", "individual_2.png"}},
  };
  for (const Case &c : cases) {
    SCOPED_TRACE(c.name);
    const TFilePath dir = scratch("sprite_" + c.name);
    std::unique_ptr<TPropertyGroup> props(
        Tiio::makeWriterProperties("spritesheet"));
    ASSERT_TRUE(props);
    for (const auto &s : c.settings) set(props.get(), s.first, s.second);
    {
      TLevelWriterP lw(dir + (c.name + ".spritesheet"),
                       props.get());  // (it clones them)
      for (int i = 0; i < 3; ++i)
        lw->getFrameWriter(TFrameId(i + 1))
            ->save(TRasterImageP(spriteFrame(i)));
    }
    for (const std::string &png : c.pictures) {
      SCOPED_TRACE(png);
      expectHash("sprite/" + png, rasterHash(loadRaster(dir + png)));
    }
    const TFilePath text = dir + (c.name + ".txt");
    if (c.name != "individual")
      expectHash("sprite/" + c.name + ".txt", fileHash(text));
    else
      EXPECT_FALSE(TFileStatus(text).doesExist());
  }
}

#endif  // QT_CORE_LIB

//-----------------------------------------------------------------------------
// tzm (meta levels) and mesh: the formats of the meta and mesh images

TEST_F(ImageFormats, TzmIsWrittenAndReadBackTheSame) {
  const TFilePath fp = scratch("tzm") + "meta.tzm";
  {
    TLevelWriterP lw(fp);
    // non-ASCII, to see it encoded and decoded as UTF-8
    lw->setCreatorW(L"NextToonz テスト 1.0");
    TMetaImage *image = new TMetaImage();
    {
      TMetaImage::Writer writer(*image);
      TMetaObjectP obj(new TMetaObject("example"));
      obj->data()["x"].setDouble(12.5);
      obj->data()["name"].setString("caf\xc3\xa9");
      writer->push_back(obj);
    }
    lw->getFrameWriter(TFrameId(3))->save(TImageP(image));
  }
  expectHash("tzm/bytes", fileHash(fp));
  TLevelReaderP lr(fp);
  TLevelP level = lr->loadInfo();
  ASSERT_TRUE(level);
  EXPECT_EQ(lr->getCreatorW(), L"NextToonz テスト 1.0");
  ASSERT_EQ(level->getFrameCount(), 1);
  EXPECT_EQ(level->begin()->first, TFrameId(3));
  TImageP back = lr->getFrameReader(TFrameId(3))->load();
  const TMetaImage *meta = dynamic_cast<const TMetaImage *>(back.getPointer());
  ASSERT_NE(meta, nullptr);
  TMetaImage::Reader reader(*meta);
  ASSERT_EQ(reader->size(), 1u);
  EXPECT_EQ((*reader)[0]->data()["name"].getString(), "caf\xc3\xa9");
  EXPECT_EQ((*reader)[0]->data()["x"].getDouble(), 12.5);
}

TEST_F(ImageFormats, MeshIsWrittenAndReadBackTheSame) {
  TMeshImageP mi(new TMeshImage());
  TTextureMeshP mesh(new TTextureMesh());
  int a = mesh->addVertex(TTextureMesh::vertex_type(RigidPoint(0, 0)));
  int b = mesh->addVertex(TTextureMesh::vertex_type(RigidPoint(100, 0)));
  int c = mesh->addVertex(TTextureMesh::vertex_type(RigidPoint(50, 80)));
  int d = mesh->addVertex(TTextureMesh::vertex_type(RigidPoint(150, 70)));
  mesh->addFace(a, b, c);
  mesh->addFace(b, d, c);
  mi->meshes().push_back(mesh);
  mi->setDpi(72, 72);

  const TFilePath fp = scratch("mesh") + "mesh.mesh";
  {
    TLevelWriterP lw(fp);
    lw->getFrameWriter(TFrameId(1))->save(TImageP(mi.getPointer()));
  }
  expectHash("mesh/bytes", fileHash(fp));
  TLevelReaderP lr(fp);
  TLevelP level = lr->loadInfo();
  ASSERT_TRUE(level);
  TMeshImageP back = lr->getFrameReader(TFrameId(1))->load();
  ASSERT_TRUE(back);
  ASSERT_EQ(back->meshes().size(), 1u);
  const TTextureMesh &m = *back->meshes()[0];
  EXPECT_EQ(m.verticesCount(), 4);
  EXPECT_EQ(m.facesCount(), 2);
  EXPECT_EQ(TPointD(m.vertex(3).P()), TPointD(150, 70));
}
