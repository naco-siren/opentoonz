// The movies written by the system (shell/shellmovie.h), read back by the
// system: the colours and what marks them, the frames and how long they last,
// the sound, what is there when a render stops, and a scene rendered to one.

#include "shell_test_env.h"

#include "shell/shellexport.h"
#include "shell/shellmovie.h"

#include "engine/ntengine.h"
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"

#include "toonz/boardsettings.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toutputproperties.h"

#include "tconvert.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "trasterimage.h"
#include "trop.h"
#include "tsound_t.h"
#include "tthreadmessage.h"
#include "ttextservice.h"
#include "ttextservice_apple.h"

#import <AVFoundation/AVFoundation.h>

#include <cmath>
#include <cstdlib>
#include <thread>
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;
using shell_test::engine;
using shell_test::project;
using shell_test::scratch;

namespace {

struct Movie {
  bool isThere = false;
  std::vector<TRaster32P> frames;  // rows from the bottom, as ours
  std::vector<double> times;
  double duration = 0, soundDuration = 0;
  double soundRate  = 0;
  int soundChannels = 0;
  std::vector<short> sound;
  std::string codec, primaries, transfer, matrix;
  TRaster32P at(size_t i) const { return i < frames.size() ? frames[i] : TRaster32P(1, 1); }
};

std::string text(CMFormatDescriptionRef format, CFStringRef key) {
  NSString *s = (__bridge NSString *)CMFormatDescriptionGetExtension(format, key);
  return s ? s.UTF8String : "";
}

Movie read(const fs::path &path) {
  Movie m;
  if (!fs::exists(path)) return m;
  @autoreleasepool {
    AVURLAsset *asset   = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:@(path.c_str())]];
    AVAssetTrack *video = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
    AVAssetTrack *audio = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
    if (!video) return m;
    m.isThere  = true;
    m.duration = CMTimeGetSeconds(video.timeRange.duration);
    CMFormatDescriptionRef format =
        (__bridge CMFormatDescriptionRef)video.formatDescriptions.firstObject;
    const FourCharCode code = CMFormatDescriptionGetMediaSubType(format);
    m.codec                 = {char(code >> 24), char(code >> 16), char(code >> 8), char(code)};
    m.primaries             = text(format, kCMFormatDescriptionExtension_ColorPrimaries);
    m.transfer              = text(format, kCMFormatDescriptionExtension_TransferFunction);
    m.matrix                = text(format, kCMFormatDescriptionExtension_YCbCrMatrix);

    AVAssetReader *reader              = [AVAssetReader assetReaderWithAsset:asset error:nil];
    AVAssetReaderTrackOutput *pictures = [AVAssetReaderTrackOutput
        assetReaderTrackOutputWithTrack:video
                         outputSettings:@{
                           (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA)
                         }];
    [reader addOutput:pictures];
    [reader startReading];
    while (CMSampleBufferRef sample = [pictures copyNextSampleBuffer]) {
      if (CVImageBufferRef b = CMSampleBufferGetImageBuffer(sample)) {
        CVPixelBufferLockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
        const int lx = int(CVPixelBufferGetWidth(b)), ly = int(CVPixelBufferGetHeight(b));
        const auto *from = static_cast<const uint8_t *>(CVPixelBufferGetBaseAddress(b));
        TRaster32P r(lx, ly);
        for (int y = 0; y < ly; ++y)
          for (int x = 0; x < lx; ++x) {
            const uint8_t *p         = from + y * CVPixelBufferGetBytesPerRow(b) + 4 * x;
            r->pixels(ly - 1 - y)[x] = TPixel32(p[2], p[1], p[0], p[3]);
          }
        CVPixelBufferUnlockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
        m.frames.push_back(r);
        m.times.push_back(CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample)));
      }
      CFRelease(sample);
    }
    if (!audio) return m;
    m.soundDuration                      = CMTimeGetSeconds(audio.timeRange.duration);
    const AudioStreamBasicDescription *d = CMAudioFormatDescriptionGetStreamBasicDescription(
        (__bridge CMFormatDescriptionRef)audio.formatDescriptions.firstObject);
    m.soundRate     = d->mSampleRate;
    m.soundChannels = int(d->mChannelsPerFrame);
    reader          = [AVAssetReader assetReaderWithAsset:asset error:nil];
    AVAssetReaderTrackOutput *sound =
        [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:audio
                                                   outputSettings:@{
                                                     AVFormatIDKey : @(kAudioFormatLinearPCM),
                                                     AVLinearPCMBitDepthKey : @16,
                                                     AVLinearPCMIsFloatKey : @NO,
                                                     AVLinearPCMIsBigEndianKey : @NO,
                                                     AVLinearPCMIsNonInterleaved : @NO
                                                   }];
    [reader addOutput:sound];
    [reader startReading];
    while (CMSampleBufferRef sample = [sound copyNextSampleBuffer]) {
      if (CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample)) {
        const size_t bytes = CMBlockBufferGetDataLength(block), had = m.sound.size();
        m.sound.resize(had + bytes / 2);
        CMBlockBufferCopyDataBytes(block, 0, bytes, m.sound.data() + had);
      }
      CFRelease(sample);
    }
  }
  return m;
}

// Eight colours side by side; below a quarter of the height nothing at all,
// and above it half of each colour
const TPixel32 Colours[] = {{255, 255, 255}, {0, 0, 0},      {200, 30, 30},   {30, 160, 60},
                            {40, 60, 200},   {240, 200, 40}, {128, 128, 128}, {230, 170, 140}};

TRaster32P bars(int lx, int ly, bool isTransparent) {
  TRaster32P r(lx, ly);
  for (int y = 0; y < ly; ++y)
    for (int x = 0; x < lx; ++x) {
      TPixel32 p = Colours[x * 8 / lx];
      if (isTransparent && y < ly / 4)
        p = TPixel32(0, 0, 0, 0);
      else if (isTransparent && y < ly / 2)
        p = TPixel32(p.r / 2, p.g / 2, p.b / 2, 128);
      r->pixels(y)[x] = p;
    }
  return r;
}

TRaster32P plain(int lx, int ly, const TPixel32 &colour) {
  TRaster32P r(lx, ly);
  r->fill(colour);
  return r;
}

int difference(const TPixel32 &a, const TPixel32 &b) {
  return std::max(
      {std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b), std::abs(a.m - b.m)});
}

// A tone: left and right of their own
TSoundTrackP tone(int rate, int samples) {
  TSoundTrackStereo16 *t = new TSoundTrackStereo16(rate, 2, samples);
  for (int i = 0; i < samples; ++i)
    t->samples()[i] =
        TStereo16Sample(short(9000 * std::sin(i * 0.05)), short(5000 * std::sin(i * 0.02)));
  return t;
}

class ShellMovie : public ::testing::Test {
protected:
  fs::path m_dir;
  void SetUp() override {
    initMovieIo();
    m_dir = fs::path(scratch().getWideString()) / "movies";
    fs::permissions(m_dir, fs::perms::owner_all, m_ignored);
    fs::remove_all(m_dir);
    fs::create_directories(m_dir);
  }
  void TearDown() override { TImageWriter::setBackgroundColor(TPixel32(255, 255, 255)); }
  void write(const fs::path &path, const std::vector<TRaster32P> &frames, double fps = 24,
             const TSoundTrackP &sound = TSoundTrackP()) {
    TLevelWriterP writer(TFilePath(path.wstring()));
    writer->setFrameRate(fps);
    if (sound) writer->saveSoundTrack(sound.getPointer());
    int f = 0;
    for (const TRaster32P &r : frames)
      writer->getFrameWriter(TFrameId(++f))->save(TRasterImageP(r));
  }
  // Not in the iPad's simulator (iOS 15.0): it says that there is no encoder
  static bool hasProRes() {
#if TARGET_OS_SIMULATOR
    return false;
#else
    return true;
#endif
  }
  static std::vector<const char *> names() {
    return hasProRes() ? std::vector<const char *>{"a.mp4", "a.mov"}
                       : std::vector<const char *>{"a.mp4"};
  }
  std::error_code m_ignored;
};

#define NEEDS_PRORES()                                                                             \
  if (!hasProRes()) GTEST_SKIP() << "no ProRes encoder here"

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(ShellMovie, Mp4HasTheColoursAndSaysWhichTheyAre) {
  write(m_dir / "a.mp4", {bars(640, 360, false), bars(640, 360, false)});
  const Movie m = read(m_dir / "a.mp4");
  ASSERT_TRUE(m.isThere);
  EXPECT_EQ(m.codec, "avc1");
  EXPECT_EQ(m.primaries, "ITU_R_709_2");
  EXPECT_EQ(m.transfer, "ITU_R_709_2");
  EXPECT_EQ(m.matrix, "ITU_R_709_2");
  ASSERT_EQ(m.frames.size(), 2u);
  EXPECT_EQ(m.frames[1]->getSize(), TDimension(640, 360));
  for (int i = 0; i < 8; ++i)
    EXPECT_LE(difference(m.frames[1]->pixels(180)[80 * i + 40], Colours[i]), 4) << i;
}

TEST_F(ShellMovie, WhatIsTransparentIsOverTheBackgroundInMp4) {
  TImageWriter::setBackgroundColor(TPixel32(40, 60, 200));
  write(m_dir / "a.mp4", {bars(640, 360, true)});
  const Movie m = read(m_dir / "a.mp4");
  ASSERT_EQ(m.frames.size(), 1u);
  EXPECT_LE(difference(m.frames[0]->pixels(45)[40], TPixel32(40, 60, 200)), 4);
  // white, half of it
  EXPECT_LE(difference(m.frames[0]->pixels(135)[40], TPixel32(147, 157, 227)), 4);
  EXPECT_LE(difference(m.frames[0]->pixels(300)[40], TPixel32(255, 255, 255)), 4);
}

TEST_F(ShellMovie, MovKeepsTheTransparency) {
  NEEDS_PRORES();
  write(m_dir / "a.mov", {bars(640, 360, true)});
  const Movie m = read(m_dir / "a.mov");
  ASSERT_EQ(m.frames.size(), 1u);
  EXPECT_EQ(m.codec, "ap4h");
  EXPECT_EQ(m.matrix, "ITU_R_709_2");
  EXPECT_EQ(m.frames[0]->getSize(), TDimension(640, 360));
  for (int i = 0; i < 8; ++i) {
    const TPixel32 c = Colours[i];
    const int x      = 80 * i + 40;
    EXPECT_LE(difference(m.frames[0]->pixels(300)[x], c), 2) << i;
    EXPECT_LE(difference(m.frames[0]->pixels(135)[x], TPixel32(c.r / 2, c.g / 2, c.b / 2, 128)), 2)
        << i;
    EXPECT_EQ(m.frames[0]->pixels(45)[x].m, 0) << i;
  }
}

TEST_F(ShellMovie, AnOddSizeLosesNoRowAndNoColumn) {
  write(m_dir / "a.mp4", {bars(641, 361, false)});
  Movie m = read(m_dir / "a.mp4");
  ASSERT_EQ(m.frames.size(), 1u);
  EXPECT_EQ(m.frames[0]->getSize(), TDimension(642, 362));
  // the last column once more, not black
  EXPECT_LE(difference(m.frames[0]->pixels(180)[641], Colours[7]), 6);
  if (!hasProRes()) return;
  write(m_dir / "a.mov", {bars(641, 361, false)});
  m = read(m_dir / "a.mov");
  ASSERT_EQ(m.frames.size(), 1u);
  EXPECT_EQ(m.frames[0]->getSize(), TDimension(641, 361));
}

TEST_F(ShellMovie, TheFramesLastAsLongAsTheRateSays) {
  std::vector<TRaster32P> frames;
  for (int i = 0; i < 30; ++i) frames.push_back(plain(320, 180, TPixel32(8 * i, 8 * i, 8 * i)));
  struct {
    double fps, frame;
  } rates[] = {{24, 1 / 24.},
               {23.976, 1001 / 24000.},
               {29.97, 1001 / 30000.},
               {12.5, 1 / 12.5},
               {60, 1 / 60.}};
  for (const char *name : names())
    for (const auto &rate : rates) {
      write(m_dir / name, frames, rate.fps);  // over the one before it
      const Movie m = read(m_dir / name);
      ASSERT_EQ(m.frames.size(), 30u) << name << rate.fps;
      EXPECT_NEAR(m.duration, 30 * rate.frame, 0.002) << name << rate.fps;
      for (int i = 0; i < 30; ++i) {
        EXPECT_NEAR(m.times[i], i * rate.frame, 0.002) << name << rate.fps;
        EXPECT_LE(difference(m.frames[i]->pixels(90)[160], *frames[i]->pixels(0)), 4)
            << name << rate.fps << " " << i;
      }
    }
}

TEST_F(ShellMovie, TheSoundIsThereFromTheStart) {
  const std::vector<TRaster32P> frames(48, plain(320, 180, TPixel32(90, 90, 90)));
  const TSoundTrackP sound = tone(44100, 88200);
  Movie m;
  if (hasProRes()) {
    write(m_dir / "a.mov", frames, 24, sound);
    m = read(m_dir / "a.mov");
    ASSERT_EQ(m.frames.size(), 48u);
    EXPECT_EQ(m.soundRate, 44100);
    EXPECT_EQ(m.soundChannels, 2);
    ASSERT_EQ(m.sound.size(), 2u * 88200);  // as it was, to the bit
    EXPECT_EQ(std::memcmp(m.sound.data(), sound->getRawData(), m.sound.size() * 2), 0);
  }
  write(m_dir / "a.mp4", frames, 24, sound);
  m = read(m_dir / "a.mp4");
  ASSERT_EQ(m.frames.size(), 48u);
  EXPECT_EQ(m.soundRate, 44100);
  EXPECT_NEAR(m.soundDuration, 2, 0.03);
  ASSERT_GT(m.sound.size(), 2u * 80000);
  // the tone, not late: what the encoder puts before it is not heard
  const short *had = reinterpret_cast<const short *>(sound->getRawData());
  double off = 0, all = 0;
  for (int i = 2 * 4410; i < 2 * 80000; ++i) {
    off += std::pow(double(m.sound[i]) - had[i], 2);
    all += std::pow(double(had[i]), 2);
  }
  EXPECT_LT(std::sqrt(off / all), 0.05);
}

TEST_F(ShellMovie, SoundOfAnotherRateIsConvertedForMp4) {
  const std::vector<TRaster32P> frames(24, plain(320, 180, TPixel32(90, 90, 90)));
  write(m_dir / "a.mp4", frames, 24, tone(22050, 22050));
  const Movie m = read(m_dir / "a.mp4");
  EXPECT_EQ(m.soundRate, 48000);
  EXPECT_NEAR(m.soundDuration, 1, 0.03);
}

// More sound than pictures, or less: the movie is as long as its pictures
TEST_F(ShellMovie, TheMovieIsAsLongAsItsPictures) {
  const std::vector<TRaster32P> frames(24, plain(320, 180, TPixel32(90, 90, 90)));
  for (const char *name : names())
    for (int seconds : {0, 5}) {
      write(m_dir / name, frames, 24, tone(48000, seconds ? seconds * 48000 : 12000));
      const Movie m = read(m_dir / name);
      EXPECT_EQ(m.frames.size(), 24u) << name << seconds;
      EXPECT_NEAR(m.duration, 1, 0.002) << name << seconds;
      EXPECT_NEAR(m.soundDuration, seconds ? 1 : 0.25, 0.03) << name << seconds;
    }
}

TEST_F(ShellMovie, WhatCannotBeWrittenIsSaid) {
  const fs::path closed = m_dir / "closed";
  fs::create_directories(closed);
  fs::permissions(closed, fs::perms::owner_read | fs::perms::owner_exec);
  EXPECT_THROW(write(closed / "a.mp4", {bars(320, 180, false)}), TException);
  EXPECT_THROW(write(m_dir / "none" / "a.mov", {bars(320, 180, false)}), TException);
  fs::permissions(closed, fs::perms::owner_all);
  EXPECT_TRUE(fs::is_empty(closed));
  // frames of two sizes: what there is stays
  EXPECT_THROW(write(m_dir / "a.mp4", {bars(320, 180, false), bars(640, 360, false)}), TException);
  EXPECT_EQ(read(m_dir / "a.mp4").frames.size(), 1u);
  // no frame: no file
  write(m_dir / "b.mp4", {});
  EXPECT_FALSE(fs::exists(m_dir / "b.mp4"));
}

//-----------------------------------------------------------------------------
// Scenes, rendered by several threads

namespace {
struct Rendered {
  int done = 0, failed = 0;
  bool isCanceled = false;
};

Rendered render(const std::string &scene, const fs::path &to, int cancelAfter = 0, int board = 0) {
  Rendered r;
  nt::Status status;
  const std::string path =
      (fs::path(project().getWideString()) / "scenes" / (scene + ".tnz")).string();
  std::unique_ptr<ToonzScene> toonzScene(new ToonzScene());
  status = nt::SceneAccess::load(engine(), toonzScene.get(), path.c_str());
  EXPECT_TRUE(status.ok()) << status.message();
  if (board) {
    BoardSettings *b = toonzScene->getProperties()->getOutputProperties()->getBoardSettings();
    b->setActive(true);
    b->setDuration(board);
  }
  std::unique_ptr<nt::Scene> s(nt::SceneAccess::adopt(engine(), toonzScene.get(), &status));
  EXPECT_TRUE(s) << status.message();
  if (!s) return r;
  std::unique_ptr<nt::RenderJob> job(s->newRenderJob(to.string().c_str(), &status));
  EXPECT_TRUE(job) << status.message();
  if (!job) return r;
  job->setThreadCount(4);
  struct Stop {
    nt::RenderJob *job;
    int after;
  } stop{job.get(), cancelAfter};
  if (cancelAfter)
    job->setFrameCallback(
        [](void *context, const nt::FrameReport &) {
          Stop &stop = *static_cast<Stop *>(context);
          if (--stop.after == 0) stop.job->cancel();
        },
        &stop, nt::CallbackThread::render);
  status       = job->run();
  r.done       = job->framesDone();
  r.failed     = job->framesFailed();
  r.isCanceled = job->canceled();
  return r;
}

double meanDifference(const TRaster32P &a, const TRaster32P &b) {
  double sum = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p = a->pixels(y)[x], q = b->pixels(y)[x];
      sum += std::abs(p.r - q.r) + std::abs(p.g - q.g) + std::abs(p.b - q.b);
    }
  return sum / (3.0 * a->getLx() * a->getLy());
}
}  // namespace

TEST_F(ShellMovie, ASceneIsRenderedToOneInOrder) {
  const fs::path movie = m_dir / names().back();
  const double close   = hasProRes() ? 1 : 3;
  const Rendered r     = render("pegbar_hierarchy", movie);
  EXPECT_EQ(r.failed, 0);
  render("pegbar_hierarchy", m_dir / "x.png");
  const Movie m = read(movie);
  ASSERT_GT(m.frames.size(), 4u);
  EXPECT_EQ(int(m.frames.size()), r.done);
  int moving = 0;
  std::vector<TRaster32P> pictures;
  for (size_t i = 0; i < m.frames.size(); ++i) {
    char name[16];
    snprintf(name, sizeof name, "x.%04zu.png", i + 1);
    TRasterP picture;
    ASSERT_TRUE(TImageReader::load(TFilePath((m_dir / name).wstring()), picture)) << name;
    if (!hasProRes()) {  // an mp4 has what is transparent over white
      const TRaster32P over(picture->getSize());
      over->fill(TPixel32(255, 255, 255));
      TRop::over(over, picture);
      picture = over;
    }
    pictures.push_back(picture);
    ASSERT_EQ(pictures[i]->getSize(), m.frames[i]->getSize());
    EXPECT_LT(meanDifference(pictures[i], m.frames[i]), close) << i;
    if (i && meanDifference(pictures[i], m.frames[i - 1]) > close) ++moving;
  }
  // (or their order would say nothing)
  EXPECT_GT(moving, 2);
}

TEST_F(ShellMovie, ARenderThatIsStoppedLeavesTheFramesItHad) {
  const Rendered r = render("pegbar_hierarchy", m_dir / "a.mp4", 2);
  EXPECT_TRUE(r.isCanceled);
  const Movie m = read(m_dir / "a.mp4");
  EXPECT_TRUE(m.isThere);
  EXPECT_EQ(int(m.frames.size()), r.done);
}

// Export: the frames that were asked for, under the name that was asked for,
// and the main thread does not wait for the end of the file
TEST_F(ShellMovie, ASceneIsExportedToOne) {
  shell_test::ShellTest::Shell &shell = shell_test::ShellTest::shell();
  shell.documentHost.answer           = shell_test::DocumentHost::Answer::DontSave;
  for (const char *name : names()) {
    ASSERT_TRUE(shell.document.open(project() + "scenes" + "pegbar_hierarchy.tnz"));
    ShellExport::Settings s = ShellExport::settings(shell.app);
    s.format = fs::path(name).extension() == ".mov" ? ShellExport::Format::Mov
                                                    : ShellExport::Format::Mp4;
    s.folder = TFilePath(m_dir.wstring());
    s.name   = L"shot_03";
    s.isAll  = false;
    s.from   = 2;
    s.to     = 4;
    ShellExport e(shell.app, *engine());
    ASSERT_TRUE(e.start(s));
    while (e.work() < ShellExport::State::Done) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      bool isThere = false;
      TThread::mainThreadDispatcher()->post([&] { isThere = true; });
      TThread::mainThreadDispatcher()->waitUntil([&] { return isThere; });
    }
    ASSERT_EQ(e.work(), ShellExport::State::Done) << ::to_string(e.problem());
    ASSERT_EQ(e.files().size(), 1u);
    const fs::path file = m_dir / ("shot_03" + fs::path(name).extension().string());
    EXPECT_EQ(e.files()[0], TFilePath(file.wstring()));
    const Movie m = read(file);
    ASSERT_TRUE(m.isThere);
    EXPECT_EQ(m.frames.size(), 3u);
  }
  shell.document.newScene();
}

// The clapperboard's frames come first, and the sound that much later
TEST_F(ShellMovie, TheSoundIsLateByTheClapperboard) {
  NEEDS_PRORES();
  struct Text {
    TTextService::Service *had = TTextService::service();
    Text() { TTextService::setService(textServiceOfApple()); }
    ~Text() { TTextService::setService(had); }
  } text;
  const Rendered r = render("sound_column", m_dir / "a.mov");
  EXPECT_EQ(r.failed, 0);
  render("sound_column", m_dir / "b.mov", 0, 5);
  const Movie a = read(m_dir / "a.mov"), b = read(m_dir / "b.mov");
  ASSERT_TRUE(a.isThere);
  ASSERT_TRUE(b.isThere);
  ASSERT_EQ(b.frames.size(), a.frames.size() + 5);
  for (int i = 1; i < 5; ++i) EXPECT_LT(meanDifference(b.frames[i], b.frames[0]), 0.01) << i;
  EXPECT_GT(meanDifference(b.frames[4], a.frames[0]), 1);
  EXPECT_LT(meanDifference(b.frames[5], a.frames[0]), 0.01);
  ASSERT_GT(a.soundRate, 0);
  const double fps  = a.frames.size() / a.duration;
  const size_t late = size_t(5 * a.soundRate / fps) * a.soundChannels;
  ASSERT_GT(b.sound.size(), late + 2000);
  ASSERT_GT(a.sound.size(), 2000u);
  int loud = 0, wrong = 0;
  for (size_t i = 0; i < late; ++i) wrong += b.sound[i] != 0;
  for (size_t i = 0; i < std::min(a.sound.size(), b.sound.size() - late); ++i) {
    loud += a.sound[i] != 0;
    wrong += a.sound[i] != b.sound[late + i];
  }
  EXPECT_GT(loud, 1000);
  EXPECT_EQ(wrong, 0);
}

// The tone goes on through all of the frames, the last one as well
TEST_F(ShellMovie, EveryFrameHasItsSound) {
  NEEDS_PRORES();
  render("sound_column", m_dir / "a.mov");
  const Movie m = read(m_dir / "a.mov");
  ASSERT_GT(m.frames.size(), 1u);
  const double perFrame = m.soundRate * m.duration / m.frames.size();
  for (size_t f = 0; f < m.frames.size(); ++f) {
    int loudest = 0;
    // (the middle half of it)
    for (size_t i = size_t((f + 0.25) * perFrame); i < size_t((f + 0.75) * perFrame); ++i)
      if (i * m.soundChannels < m.sound.size())
        loudest = std::max(loudest, std::abs(m.sound[i * m.soundChannels]));
    EXPECT_GT(loudest, 1000) << "frame " << f + 1 << " of " << m.frames.size();
  }
}

// What the form lets through (ShellExport::isSizeGood()) is written
TEST_F(ShellMovie, TheSmallestAndTheLargestAreWritten) {
#if TARGET_OS_SIMULATOR
  GTEST_SKIP() << "the simulator has another encoder";
#endif
  for (const TDimension &d : {TDimension(16, 16), TDimension(8192, 4320)}) {
    ASSERT_TRUE(ShellExport::isSizeGood(ShellExport::Format::Mp4, d));
    write(m_dir / "a.mp4", {plain(d.lx, d.ly, TPixel32(90, 90, 90))});
    const Movie m = read(m_dir / "a.mp4");
    ASSERT_EQ(m.frames.size(), 1u) << d.lx;
    EXPECT_EQ(m.frames[0]->getSize(), d);
  }
}
