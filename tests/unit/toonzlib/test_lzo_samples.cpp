// What every frame of every .tlv and .tzl in the repository decompresses to,
// recorded in data/lzo_samples/frames.txt with the LZO library 2.10, before
// our own streams (tlzo.h) took its place (doc/nexttoonz_macos_min.md, section
// 5); samples added since, with our own. Where the icons are is since the same
// day as test_tlv_frames.cpp has it (known issue 185).
//
// A line of the record is
//   <file> <frame> <what> <width>x<height> <savebox> <FNV-1a of the pixels>
// where <what> is the image, or the icon the level keeps of it (each is a
// block of LZO's of its own). The pixels are all of the raster's, row by row.
//
//   NEXTTOONZ_LZO_SAMPLES_WRITE=<file>    writes the record instead
//   NEXTTOONZ_LZO_SAMPLES_REWRITE=<dir>   keeps the levels this build writes
//       (tools/sidebyside/official_reads_tlv.py has the official release
//       read them)

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "tpixelcm.h"
#include "trastercm.h"
#include "ttoonzimage.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using nexttoonz_test::makeScratchDir;

namespace {

const fs::path kData = NEXTTOONZ_TOONZLIB_DATA_DIR;
const fs::path kRoot = (kData / "../../../..").lexically_normal();

TFilePath toonzPath(const fs::path &p) { return TFilePath(p.wstring()); }

// every level under tests/ and tools/, so that a new sample has to be recorded
std::vector<std::string> samples() {
  std::vector<std::string> out;
  for (const char *top : {"tests", "tools"})
    for (const auto &e : fs::recursive_directory_iterator(kRoot / top)) {
      const std::string ext = e.path().extension().string();
      if (e.is_regular_file() && (ext == ".tlv" || ext == ".tzl"))
        out.push_back(e.path().lexically_relative(kRoot).generic_string());
    }
  std::sort(out.begin(), out.end());
  return out;
}

std::string describe(const TToonzImageP &img) {
  TRasterCM32P ras = img->getRaster();
  uint64_t h       = 1469598103934665603ull;
  ras->lock();
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) {
      const uint32_t v = ras->pixels(y)[x].getValue();
      for (int i = 0; i < 4; ++i) {
        h ^= (v >> (8 * i)) & 0xff;
        h *= 1099511628211ull;
      }
    }
  ras->unlock();
  const TRect b = img->getSavebox();
  char text[128];
  snprintf(text, sizeof text, "%dx%d %d,%d,%d,%d %016llx", ras->getLx(),
           ras->getLy(), b.x0, b.y0, b.x1, b.y1, (unsigned long long)h);
  return text;
}

// "<frame> <what>" -> its description
using Frames = std::map<std::string, std::string>;

Frames read(const fs::path &file) {
  Frames out;
  TLevelReaderP reader(toonzPath(file));
  TLevelP level = reader->loadInfo();
  for (auto it = level->begin(); it != level->end(); ++it) {
    const std::string frame = it->first.expand(TFrameId::NO_PAD);
    for (const char *what : {"image", "icon"}) {
      TImageReaderP r = reader->getFrameReader(it->first);
      TToonzImageP img;
      try {
        img = std::string(what) == "icon" ? r->loadIcon() : r->load();
      } catch (const TException &e) {
        // what the reader refuses stays refused
        out[frame + " " + what] = "refused: " + ::to_string(e.getMessage());
        continue;
      }
      if (!img || !img->getRaster()) {
        ADD_FAILURE() << file << " frame " << frame << ": no " << what;
        continue;
      }
      out[frame + " " + what] = describe(img);
    }
  }
  return out;
}

std::map<std::string, Frames> record() {
  std::map<std::string, Frames> out;
  std::ifstream in(kData / "lzo_samples/frames.txt");
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream s(line);
    std::string file, frame, what, rest;
    s >> file >> frame >> what >> std::ws;
    std::getline(s, rest);
    out[file][frame + " " + what] = rest;
  }
  return out;
}

}  // namespace

TEST(LzoSamples, EveryFrameDecompressesToTheRecordedPixels) {
  const std::vector<std::string> files = samples();
  ASSERT_FALSE(files.empty());
  if (const char *writeTo = getenv("NEXTTOONZ_LZO_SAMPLES_WRITE")) {
    std::ofstream out(writeTo);
    out << "# LzoSamples (test_lzo_samples.cpp)\n";
    for (const std::string &file : files)
      for (const auto &[frame, text] : read(kRoot / file))
        out << file << " " << frame << " " << text << "\n";
    return;
  }
  const std::map<std::string, Frames> want = record();
  EXPECT_EQ(want.size(), files.size());
  for (const std::string &file : files) {
    SCOPED_TRACE(file);
    auto it = want.find(file);
    if (it == want.end()) {
      ADD_FAILURE() << "not in data/lzo_samples/frames.txt";
      continue;
    }
    EXPECT_EQ(read(kRoot / file), it->second);
  }
}

// What this build writes of them it reads back to the same pixels.
TEST(LzoSamples, WrittenAgainTheyReadBackTheSame) {
  const char *keep = getenv("NEXTTOONZ_LZO_SAMPLES_REWRITE");
  const fs::path folder =
      keep ? fs::path(keep)
           : fs::path(
                 ::to_string(makeScratchDir("lzo_samples").getWideString()));
  for (const std::string &file : samples()) {
    SCOPED_TRACE(file);
    const fs::path to = folder / file;
    fs::create_directories(to.parent_path());
    fs::remove(to);
    {
      TLevelReaderP reader(toonzPath(kRoot / file));
      TLevelP level = reader->loadInfo();
      TLevelWriterP writer(toonzPath(to));
      if (level->getPalette()) writer->setPalette(level->getPalette());
      for (auto it = level->begin(); it != level->end(); ++it) {
        TImageP img = reader->getFrameReader(it->first)->load();
        ASSERT_TRUE(img);
        writer->getFrameWriter(it->first)->save(img);
      }
    }
    // (the icons are made again from the images)
    Frames want = read(kRoot / file), got = read(to);
    for (Frames *f : {&want, &got})
      for (auto it = f->begin(); it != f->end();)
        it = it->first.find(" icon") != std::string::npos ? f->erase(it)
                                                          : std::next(it);
    EXPECT_EQ(got, want);
  }
}
