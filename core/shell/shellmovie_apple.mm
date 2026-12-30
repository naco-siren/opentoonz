#include "shell/shellmovie.h"

#include "tfiletype.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "trasterimage.h"
#include "trop.h"
#include "tsop.h"
#include "tsound.h"
#include "tsystem.h"

#import <AVFoundation/AVFoundation.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

// 23.976 and its like are 24000/1001: the clapperboard's, not three digits
CMTime durationOfFrame(double fps) {
  if (!(fps > 0)) fps = 24;
  const double whole = std::round(fps * 1.001);
  if (std::fabs(fps - whole / 1.001) < 0.003 && std::fabs(fps - std::round(fps)) > 0.003)
    return CMTimeMake(1001, int32_t(whole) * 1000);
  return CMTimeMake(1000, int32_t(std::lround(fps * 1000)));
}

class MovieWriter final : public TLevelWriter {
public:
  MovieWriter(const TFilePath &path, TPropertyGroup *info)
      : TLevelWriter(path, info), m_isOpaque(path.getType() == "mp4") {
    m_frameRate = 24;
  }
  ~MovieWriter() override {
    @autoreleasepool {
      finish();
    }
  }

  static TLevelWriter *create(const TFilePath &path, TPropertyGroup *info) {
    return new MovieWriter(path, info);
  }

  TImageWriterP getFrameWriter(TFrameId fid) override;
  bool isStreamed() const override { return true; }
  void setFrameRate(double fps) override { m_frameRate = fps; }

  void saveSoundTrack(TSoundTrack *track) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_writer) fail("The sound comes after the first frame");
    if (!track || track->getSampleCount() <= 0) return;
    // whole numbers of 16 bits, at a rate that AAC has
    const int rate     = int(track->getSampleRate());
    const int channels = std::min(track->getChannelCount(), 2);
    TSoundTrackFormat format(m_isOpaque && rate != 44100 ? 48000 : rate, 16, channels, TSound::INT);
    m_sound = TSop::convert(TSoundTrackP(track), format);
  }

  void save(const TImageP &image) {
    @autoreleasepool {
      std::lock_guard<std::mutex> lock(m_mutex);
      TRasterImageP ri = image;
      if (!ri || !ri->getRaster()) fail("Not a picture of pixels");
      TRaster32P raster = ri->getRaster();
      if (!raster) {
        raster = TRaster32P(ri->getRaster()->getSize());
        TRop::convert(raster, ri->getRaster());
      }
      if (!m_writer) start(raster->getSize());
      if (raster->getSize() != m_size) fail("The frames differ in size");
      waitFor(m_video);
      CVPixelBufferRef buffer = nullptr;
      if (CVPixelBufferPoolCreatePixelBuffer(nullptr, m_adaptor.pixelBufferPool, &buffer) !=
          kCVReturnSuccess)
        fail("Not enough memory");
      fill(buffer, raster);
      const BOOL ok =
          [m_adaptor appendPixelBuffer:buffer
                  withPresentationTime:CMTimeMultiply(durationOfFrame(m_frameRate), m_frames)];
      CVPixelBufferRelease(buffer);
      if (!ok) failAsWriter();
      ++m_frames;
    }
  }

private:
  const bool m_isOpaque;
  std::mutex m_mutex;
  TSoundTrackP m_sound;
  TDimension m_size{0, 0};
  int m_frames                                    = 0;
  AVAssetWriter *m_writer                         = nil;
  AVAssetWriterInput *m_video                     = nil;
  AVAssetWriterInput *m_audio                     = nil;
  AVAssetWriterInputPixelBufferAdaptor *m_adaptor = nil;
  dispatch_group_t m_audioIsWritten               = dispatch_group_create();

  NSURL *url() const {
    return [NSURL fileURLWithPath:@(::to_string(m_path.getWideString()).c_str())];
  }

  [[noreturn]] void fail(const std::string &why) const { throw TImageException(m_path, why); }
  [[noreturn]] void failAsWriter() const {
    NSString *why = m_writer.error.localizedDescription;
    fail(why ? why.UTF8String : "The movie cannot be written");
  }

  void waitFor(AVAssetWriterInput *input) const {
    while (!input.readyForMoreMediaData) {
      if (m_writer.status != AVAssetWriterStatusWriting) failAsWriter();
      usleep(500);
    }
  }

  void start(const TDimension &size) {
    // H.264 has pixels by twos: a row more than there is, not one less, which
    // is what other programs make of an odd size
    const int lx = m_isOpaque ? (size.lx + 1) & ~1 : size.lx;
    const int ly = m_isOpaque ? (size.ly + 1) & ~1 : size.ly;
    if (TSystem::doesExistFileOrLevel(m_path)) TSystem::deleteFile(m_path);
    NSError *error = nil;
    m_writer =
        [AVAssetWriter assetWriterWithURL:url()
                                 fileType:m_isOpaque ? AVFileTypeMPEG4 : AVFileTypeQuickTimeMovie
                                    error:&error];
    if (!m_writer) fail(error.localizedDescription.UTF8String ?: "");

    NSMutableDictionary *settings = [@{
      AVVideoCodecKey : m_isOpaque ? AVVideoCodecTypeH264 : AVVideoCodecTypeAppleProRes4444,
      AVVideoWidthKey : @(lx),
      AVVideoHeightKey : @(ly),
      AVVideoColorPropertiesKey : @{
        AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
        AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
        AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2
      }
    } mutableCopy];
    if (m_isOpaque)  // as much as the Qt application asks ffmpeg for
      settings[AVVideoCompressionPropertiesKey] =
          @{AVVideoAverageBitRateKey : @(std::max(1000000.0, double(lx) * ly / 150 * 1000))};
    if (![m_writer canApplyOutputSettings:settings forMediaType:AVMediaTypeVideo])
      fail("This size cannot be written in this format");
    m_video   = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                                   outputSettings:settings];
    m_adaptor = [AVAssetWriterInputPixelBufferAdaptor
        assetWriterInputPixelBufferAdaptorWithAssetWriterInput:m_video
                                   sourcePixelBufferAttributes:@{
                                     (id)kCVPixelBufferPixelFormatTypeKey :
                                         @(kCVPixelFormatType_32BGRA),
                                     (id)kCVPixelBufferWidthKey : @(lx),
                                     (id)kCVPixelBufferHeightKey : @(ly)
                                   }];
    [m_writer addInput:m_video];
    if (m_sound) addSound();
    if (![m_writer startWriting]) failAsWriter();
    [m_writer startSessionAtSourceTime:kCMTimeZero];
    m_size = size;
    if (m_sound) writeSound();
  }

  void addSound() {
    const int channels     = m_sound->getChannelCount();
    const double rate      = m_sound->getSampleRate();
    NSDictionary *settings = m_isOpaque ? @{
      AVFormatIDKey : @(kAudioFormatMPEG4AAC),
      AVSampleRateKey : @(rate),
      AVNumberOfChannelsKey : @(channels),
      AVEncoderBitRateKey : @(96000 * channels)
    }
                                        : @{
                                            AVFormatIDKey : @(kAudioFormatLinearPCM),
                                            AVSampleRateKey : @(rate),
                                            AVNumberOfChannelsKey : @(channels),
                                            AVLinearPCMBitDepthKey : @16,
                                            AVLinearPCMIsFloatKey : @NO,
                                            AVLinearPCMIsBigEndianKey : @NO,
                                            AVLinearPCMIsNonInterleaved : @NO
                                          };
    m_audio                = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio
                                                                outputSettings:settings];
    [m_writer addInput:m_audio];
  }

  // From a thread of its own: the writer takes sound and pictures by turns,
  // and lets one wait for the other
  void writeSound() {
    AudioStreamBasicDescription d = {};
    d.mSampleRate                 = m_sound->getSampleRate();
    d.mFormatID                   = kAudioFormatLinearPCM;
    d.mFormatFlags                = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    d.mChannelsPerFrame           = UInt32(m_sound->getChannelCount());
    d.mBitsPerChannel             = 16;
    d.mFramesPerPacket            = 1;
    d.mBytesPerFrame = d.mBytesPerPacket = 2 * d.mChannelsPerFrame;
    CMAudioFormatDescriptionRef format   = nullptr;
    CMAudioFormatDescriptionCreate(nullptr, &d, 0, nullptr, 0, nullptr, nullptr, &format);

    AVAssetWriterInput *input = m_audio;
    const TSoundTrackP sound  = m_sound;
    dispatch_group_t written  = m_audioIsWritten;
    dispatch_group_enter(written);
    __block TINT32 at   = 0;
    __block bool isOver = false;
    [input
        requestMediaDataWhenReadyOnQueue:dispatch_queue_create("movie sound", DISPATCH_QUEUE_SERIAL)
                              usingBlock:^{
                                if (isOver) return;
                                const TINT32 all = sound->getSampleCount();
                                bool ok          = true;
                                while (ok && at < all && input.readyForMoreMediaData) {
                                  const TINT32 n = std::min(all - at, TINT32(d.mSampleRate) / 10);
                                  const size_t bytes       = size_t(n) * d.mBytesPerFrame;
                                  CMBlockBufferRef block   = nullptr;
                                  CMSampleBufferRef sample = nullptr;
                                  ok                       = CMBlockBufferCreateWithMemoryBlock(
                                                                 nullptr, nullptr, bytes, nullptr, nullptr, 0, bytes,
                                                                 kCMBlockBufferAssureMemoryNowFlag, &block) == noErr &&
                                                             CMBlockBufferReplaceDataBytes(
                                                                 sound->getRawData() + size_t(at) * d.mBytesPerFrame,
                                                                 block, 0, bytes) == noErr &&
                                                             CMAudioSampleBufferCreateReadyWithPacketDescriptions(
                                                                 nullptr, block, format, n,
                                                                 CMTimeMake(at, int32_t(d.mSampleRate)), nullptr,
                                                                 &sample) == noErr &&
                                                             [input appendSampleBuffer:sample];
                                  if (sample) CFRelease(sample);
                                  if (block) CFRelease(block);
                                  at += n;
                                }
                                if (ok && at < all) return;  // called again when there is room
                                isOver = true;
                                [input markAsFinished];
                                CFRelease(format);
                                dispatch_group_leave(written);
                              }];
  }

  // Rows from the top, and what is transparent over the colour that pictures
  // without transparency get
  void fill(CVPixelBufferRef buffer, const TRaster32P &raster) const {
    CVPixelBufferLockBaseAddress(buffer, 0);
    raster->lock();
    const int lx = int(CVPixelBufferGetWidth(buffer)), ly = int(CVPixelBufferGetHeight(buffer));
    uint8_t *base        = static_cast<uint8_t *>(CVPixelBufferGetBaseAddress(buffer));
    const size_t wrap    = CVPixelBufferGetBytesPerRow(buffer);
    const TPixel32 under = TImageWriter::getBackgroundColor();
    for (int y = 0; y < ly; ++y) {
      const TPixel32 *from = raster->pixels(std::max(raster->getLy() - 1 - y, 0));
      uint8_t *to          = base + y * wrap;
      for (int x = 0; x < lx; ++x, to += 4) {
        TPixel32 p = from[std::min(x, raster->getLx() - 1)];
        if (m_isOpaque && p.m != 255) {
          const int rest = 255 - p.m;
          p.r            = std::min(255, p.r + (under.r * rest + 127) / 255);
          p.g            = std::min(255, p.g + (under.g * rest + 127) / 255);
          p.b            = std::min(255, p.b + (under.b * rest + 127) / 255);
          p.m            = 255;
        }
        to[0] = p.b, to[1] = p.g, to[2] = p.r, to[3] = p.m;
      }
    }
    raster->unlock();
    CVPixelBufferUnlockBaseAddress(buffer, 0);
  }

  void finish() {
    if (!m_writer) return;
    bool isWhole = m_frames > 0;
    if (m_writer.status == AVAssetWriterStatusWriting) {
      [m_video markAsFinished];
      // (the pictures are over, so it is not waiting for one)
      while (m_audio && m_writer.status == AVAssetWriterStatusWriting &&
             dispatch_group_wait(m_audioIsWritten,
                                 dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 10))) {
      }
    }
    if (m_writer.status == AVAssetWriterStatusWriting) {
      [m_writer endSessionAtSourceTime:CMTimeMultiply(durationOfFrame(m_frameRate), m_frames)];
      dispatch_semaphore_t done = dispatch_semaphore_create(0);
      [m_writer finishWritingWithCompletionHandler:^{
        dispatch_semaphore_signal(done);
      }];
      dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    }
    isWhole = isWhole && m_writer.status == AVAssetWriterStatusCompleted;
    if (!isWhole) [NSFileManager.defaultManager removeItemAtURL:url() error:nil];
  }
};

class FrameWriter final : public TImageWriter {
public:
  FrameWriter(const TFilePath &path, MovieWriter *movie) : TImageWriter(path), m_movie(movie) {
    m_movie->addRef();
  }
  ~FrameWriter() override { m_movie->release(); }
  bool is64bitOutputSupported() override { return false; }
  void save(const TImageP &image) override { m_movie->save(image); }

private:
  MovieWriter *m_movie;
};

TImageWriterP MovieWriter::getFrameWriter(TFrameId) {
  return TImageWriterP(new FrameWriter(m_path, this));
}

}  // namespace

void initMovieIo() {
  for (const char *type : {"mp4", "mov"}) {
    TLevelWriter::define(type, MovieWriter::create, true);
    TFileType::declare(type, TFileType::RASTER_LEVEL);
  }
}
