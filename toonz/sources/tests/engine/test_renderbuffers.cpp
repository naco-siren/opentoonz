// The render job's pixel buffers, start(), wait() and cancel() (step 11d of
// doc/nexttoonz_core_noqt.md, decisions of 2026-11-27): the buffer is the
// frame the image writer gets (checked against the written files, read
// back), with buffers only nothing is written and the buffers are the
// same, 64-bit outputs give RGBA16, the hash is buffer_pixels of
// doc/nexttoonz_cli.md; and the job can be waited for with a timeout and
// canceled.

#include "engine_test_env.h"

#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"

// read back what was written (the test links the image formats)
#include "timage_io.h"
#include "traster.h"
#include "trasterimage.h"
#include "tsha256.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <algorithm>
#include <cstdlib>
#include <vector>
#include <sstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;

namespace {

std::unique_ptr<nt::Scene> open(const std::string &name) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/" + name + ".tnz").c_str(), &status));
  EXPECT_TRUE(scene) << status.message();
  return scene;
}

fs::path outDir(const std::string &name) {
  fs::path dir = fs::path(engine_test::scratch()) / "buffers" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

struct Frame {
  nt::PixelBuffer buffer;
  std::vector<std::uint8_t> data;
  std::string hash, format, noBuffer;
  bool hasBuffer = false;
};

struct Frames {
  std::mutex mutex;
  std::map<int, Frame> frames;
};

void keep(void *context, const nt::FrameReport &report) {
  Frames &f = *static_cast<Frames *>(context);
  std::lock_guard<std::mutex> lock(f.mutex);
  Frame &frame    = f.frames[report.frame];
  frame.format    = report.format;
  frame.noBuffer  = report.noBuffer;
  frame.hasBuffer = report.buffer != nullptr;
  if (report.buffer) {
    frame.buffer = *report.buffer;
    frame.hash   = report.bufferPixels;
    char h[72];
    EXPECT_TRUE(nt::pixelHash(*report.buffer, h));
    EXPECT_EQ(frame.hash, h);  // the report's hash is pixelHash()'s
    const std::uint8_t *p = report.buffer->data;  // valid during the call
    frame.data.assign(p, p + report.buffer->stride * report.buffer->height);
    frame.buffer.data = nullptr;
  }
}

// The written frame as the reader gives it back, in the buffer's layout.
std::vector<std::uint8_t> readBack(const fs::path &file, int &lx, int &ly) {
  TImageReaderP reader(TFilePath(file.wstring()));
  TRasterImageP image = reader->load();
  TRaster32P ras      = image ? image->getRaster() : TRasterP();
  std::vector<std::uint8_t> out;
  if (!ras) return out;
  lx = ras->getLx();
  ly = ras->getLy();
  ras->lock();
  for (int y = ly - 1; y >= 0; --y) {
    const TPixel32 *pix = ras->pixels(y);
    for (int x = 0; x < lx; ++x, ++pix)
      out.insert(out.end(), {pix->r, pix->g, pix->b, pix->m});
  }
  ras->unlock();
  return out;
}

std::string hashOf(const std::vector<std::uint8_t> &rgba, int lx, int ly) {
  std::string header =
      "RGBA8p " + std::to_string(lx) + " " + std::to_string(ly) + "\n";
  TSha256 sha;
  sha.update(header.data(), header.size());
  sha.update(rgba.data(), rgba.size());
  return sha.finishAsString();
}

}  // namespace

// The hash as tools/nt computes the pixels of a decoded file (the values
// are Python's hashlib over the same bytes).
TEST(PixelHash, IsBufferPixelsOfTheContract) {
  const std::uint8_t two[8] = {255, 0, 0, 255, 0, 0, 255, 255};
  nt::PixelBuffer b;
  b.width  = 2;
  b.height = 1;
  b.stride = 8;
  b.data   = two;
  char h[72];
  ASSERT_TRUE(nt::pixelHash(b, h));
  EXPECT_STREQ(h, "sha256:99a08ffd99f8900ac324f5f8314b7f345d18dade4ca218f5ed88e340980a41fb");

  const std::uint8_t one16[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 9, 9, 9, 9, 9, 9};
  nt::PixelBuffer c;
  c.width  = 1;
  c.height = 1;
  c.stride = 16;  // padding after the row is not hashed
  c.format = nt::PixelFormat::rgba16;
  c.flags  = nt::premultiplied | nt::linear;
  c.data   = one16;
  ASSERT_TRUE(nt::pixelHash(c, h));
  EXPECT_STREQ(h, "sha256:c289acf650b951b4a58d80aba00e3d54230b7a843f23b5dfeecd9a6109d71a5e");

  nt::PixelBuffer none;
  EXPECT_FALSE(nt::pixelHash(none, h));
  EXPECT_STREQ(h, "");
}

TEST(RenderBuffers, TheBufferIsTheWrittenFrame) {
  auto scene = open("raster_png_basic");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("files_and_buffers");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  Frames frames;
  job->setFrameCallback(keep, &frames);
  job->setOutput(nt::Output::filesAndBuffers);
  job->setThreadCount(4);
  ASSERT_TRUE(job->run().ok());
  ASSERT_EQ(frames.frames.size(), 8u);
  for (auto &[n, frame] : frames.frames) {
    SCOPED_TRACE(n);
    ASSERT_TRUE(frame.hasBuffer) << frame.noBuffer;
    EXPECT_EQ(frame.format, "png");
    EXPECT_EQ(frame.buffer.width, 320);
    EXPECT_EQ(frame.buffer.height, 180);
    EXPECT_EQ(frame.buffer.stride, 320u * 4);
    EXPECT_EQ(frame.buffer.format, nt::PixelFormat::rgba8);
    char name[32];
    snprintf(name, sizeof name, "x.%04d.png", n);
    int lx = 0, ly = 0;
    std::vector<std::uint8_t> file = readBack(dir / name, lx, ly);
    ASSERT_EQ(file.size(), frame.data.size());
    // PNG keeps straight alpha: an opaque pixel comes back as it was, a
    // translucent one within the rounding of a premultiplication
    bool opaque = true;
    int worst   = 0;
    for (size_t i = 0; i < file.size(); i += 4) {
      if (frame.data[i + 3] != 255) opaque = false;
      EXPECT_EQ(file[i + 3], frame.data[i + 3]) << i;
      for (int c = 0; c < 3; ++c) {
        int d = std::abs(int(file[i + c]) - int(frame.data[i + c]));
        if (frame.data[i + 3] == 255)
          EXPECT_EQ(d, 0) << i;
        else
          worst = std::max(worst, d);
      }
    }
    EXPECT_LE(worst, 1);
    if (opaque) EXPECT_EQ(frame.hash, hashOf(file, lx, ly));
  }
}

TEST(RenderBuffers, BuffersOnlyWriteNothingAndAreTheSame) {
  auto scene = open("raster_png_basic");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("buffers_only");
  std::map<int, std::string> hashes[2];
  for (int pass = 0; pass < 2; ++pass) {
    std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(
        (dir / (pass ? "b.png" : "a.png")).string().c_str(), nullptr));
    Frames frames;
    job->setFrameCallback(keep, &frames, nt::CallbackThread::render);
    job->setOutput(pass ? nt::Output::buffers : nt::Output::filesAndBuffers);
    ASSERT_TRUE(job->run().ok());
    for (auto &[n, frame] : frames.frames) hashes[pass][n] = frame.hash;
  }
  EXPECT_EQ(hashes[0], hashes[1]);
  EXPECT_EQ(hashes[1].size(), 8u);
  for (const auto &f : fs::directory_iterator(dir))
    EXPECT_EQ(f.path().filename().string().substr(0, 2), "a.");
}

TEST(RenderBuffers, SixtyFourBitOutputsGiveRgba16) {
  // a copy of the scene whose output is 64-bit
  std::string src = project() + "/scenes/raster_png_basic.tnz";
  std::string dst = project() + "/scenes/raster_png_basic_64.tnz";
  std::ifstream in(src);
  std::stringstream text;
  text << in.rdbuf();
  std::string s = text.str();
  size_t main = s.find("<output name=\"main\">");
  ASSERT_NE(main, std::string::npos);
  size_t tag = s.find("<bpp>", main);
  ASSERT_NE(tag, std::string::npos);
  size_t value = s.find("32", tag);
  ASSERT_LT(value - tag, 40u);
  s.replace(value, 2, "64");
  std::ofstream(dst) << s;
  auto scene = open("raster_png_basic_64");
  ASSERT_TRUE(scene);
  EXPECT_EQ(scene->output().bpp, 64);
  fs::path dir = outDir("rgba16");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.tif").string().c_str(), nullptr));
  Frames frames;
  job->setFrameCallback(keep, &frames);
  job->setOutput(nt::Output::buffers);
  job->setRange(1, 2);
  ASSERT_TRUE(job->run().ok());
  ASSERT_EQ(frames.frames.size(), 2u);
  for (auto &[n, frame] : frames.frames) {
    ASSERT_TRUE(frame.hasBuffer) << frame.noBuffer;
    EXPECT_EQ(frame.format, "tif");
    EXPECT_EQ(frame.buffer.format, nt::PixelFormat::rgba16);
    EXPECT_EQ(frame.buffer.stride, 320u * 8);
  }
  scene.reset();
  fs::remove(dst);
}

TEST(RenderBuffers, MultimediaRenderingHasNoBuffers) {
  auto scene = open("stage_showcase");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("multimedia");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  Frames frames;
  job->setFrameCallback(keep, &frames);
  job->setOutput(nt::Output::filesAndBuffers);
  job->setMultimedia(1);
  job->setRange(1, 1);
  ASSERT_TRUE(job->run().ok());
  ASSERT_FALSE(frames.frames.empty());
  for (auto &[n, frame] : frames.frames) {
    EXPECT_FALSE(frame.hasBuffer);
    EXPECT_NE(frame.noBuffer, "");
  }
}

TEST(RenderJobControl, WaitWithATimeoutReturns) {
  auto scene = open("fx_sweep_iwa_a");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("timeout");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  job->setThreadCount(1);
  ASSERT_TRUE(job->start().ok());
  auto before = std::chrono::steady_clock::now();
  bool ended  = job->wait(0);
  EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::seconds(2));
  if (!ended) EXPECT_FALSE(job->finished());
  EXPECT_TRUE(job->wait(-1));
  EXPECT_TRUE(job->finished());
  EXPECT_TRUE(job->status().ok()) << job->status().message();
  EXPECT_EQ(job->framesDone(), job->framesTotal());
}

namespace {
struct CancelAfterFirst {
  nt::RenderJob *job = nullptr;
  std::atomic<int> reports{0};
};
void cancelAfterFirst(void *context, const nt::FrameReport &) {
  auto &c = *static_cast<CancelAfterFirst *>(context);
  if (c.reports++ == 0) c.job->cancel();  // from a render thread
}
}  // namespace

TEST(RenderJobControl, CancelStopsTheRenderWithoutAnError) {
  auto scene = open("fx_sweep_iwa_a");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("cancel");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  CancelAfterFirst c;
  c.job = job.get();
  job->setFrameCallback(cancelAfterFirst, &c, nt::CallbackThread::render);
  job->setThreadCount(1);
  nt::Status status = job->run();
  EXPECT_TRUE(status.ok()) << status.message();
  EXPECT_TRUE(job->canceled());
  EXPECT_GE(job->framesDone(), 1);
  EXPECT_GT(job->framesSkipped(), 0);
  EXPECT_EQ(job->framesDone() + job->framesFailed() + job->framesSkipped(),
            job->framesTotal());
}

#ifdef NDEBUG
// (with assertions the call stops the program, by design)
TEST(RenderJobControl, WaitOffTheMainThreadIsAnEnvironmentError) {
  auto scene = open("raster_png_basic");
  ASSERT_TRUE(scene);
  fs::path dir = outDir("off_main");
  std::unique_ptr<nt::RenderJob> job(
      scene->newRenderJob((dir / "x.png").string().c_str(), nullptr));
  ASSERT_TRUE(job->start().ok());
  nt::Status status;
  bool ended = true;
  std::thread([&] { ended = job->wait(-1, &status); }).join();
  EXPECT_FALSE(ended);
  EXPECT_EQ(status.code(), nt::Code::environment);
  EXPECT_TRUE(job->wait(-1));
}
#endif

namespace {
std::map<int, std::string> bufferHashes(nt::Scene &scene) {
  std::unique_ptr<nt::RenderJob> job(scene.newRenderJob(nullptr, nullptr));
  Frames frames;
  job->setFrameCallback(keep, &frames);
  job->setOutput(nt::Output::buffers);
  EXPECT_TRUE(job->run().ok());
  std::map<int, std::string> hashes;
  for (auto &[n, frame] : frames.frames) hashes[n] = frame.hash;
  return hashes;
}
}  // namespace

// Known issue 51 (step 11e): the texture styles decode their paths with the
// current scene, which the render job makes the one it renders, whatever
// was opened since. The other scene here is in a copy of the project
// without the texture's files: decoded with it, the textures would be
// missing.
TEST(RenderBuffers, TheRenderedSceneDecodesItsTextures) {
  auto scene = open("texture_sequence_tlv");
  ASSERT_TRUE(scene);
  std::map<int, std::string> alone = bufferHashes(*scene);
  ASSERT_EQ(alone.size(), 8u);

  fs::path other = fs::path(engine_test::scratch()) / "other" / "reference_project";
  fs::remove_all(other.parent_path());
  fs::create_directories(other.parent_path());
  fs::copy(project(), other, fs::copy_options::recursive);
  for (const auto &f : fs::directory_iterator(other / "extras"))
    if (f.path().filename().string().rfind("texture_seq", 0) == 0)
      fs::remove(f.path());

  nt::Status status;
  std::unique_ptr<nt::Scene> later(engine()->openScene(
      (other / "scenes" / "vector_basic.tnz").string().c_str(), &status));
  ASSERT_TRUE(later) << status.message();
  EXPECT_EQ(bufferHashes(*scene), alone);

  // (and the textures do make the difference)
  std::unique_ptr<nt::Scene> without(engine()->openScene(
      (other / "scenes" / "texture_sequence_tlv.tnz").string().c_str(),
      &status));
  ASSERT_TRUE(without) << status.message();
  EXPECT_NE(bufferHashes(*without), alone);
}
