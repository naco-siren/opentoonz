// The system's sound output for ShellSound: AVAudioEngine with a node that
// asks a ShellSoundVoice for the samples.

#include "shell/shellsound.h"

#import <AVFoundation/AVFoundation.h>
#include <TargetConditionals.h>
#include <mach/mach_time.h>

#include <mutex>

namespace {

const double idleSeconds = 3;  // before the device is let go of

// Of a voice for one sample rate. All of it on one queue: starting the device
// can take a tenth of a second.
class Engine {
  AVAudioEngine *m_engine = nil;
  AVAudioFormat *m_format = nil;
  id<NSObject> m_observer = nil;
  const std::shared_ptr<ShellSoundVoice> m_voice;
  // (of the block's as well, which may outlive this)
  const std::shared_ptr<std::atomic<double>> m_latency = std::make_shared<std::atomic<double>>(0.);
  const double m_rate, m_volume;
  const bool m_isPulled;

public:
  Engine(std::shared_ptr<ShellSoundVoice> voice, double rate, double volume, bool isPulled)
      : m_voice(std::move(voice)), m_rate(rate), m_volume(volume), m_isPulled(isPulled) {}
  ~Engine() { end(); }

  bool isThere() const { return m_engine; }
  void observe(void (^changed)()) {
    if (m_observer) [NSNotificationCenter.defaultCenter removeObserver:m_observer];
    m_observer = [NSNotificationCenter.defaultCenter
        addObserverForName:AVAudioEngineConfigurationChangeNotification
                    object:m_engine
                     queue:nil
                usingBlock:^(NSNotification *) {
                  changed();
                }];
  }

  // False: there is no device, or it does not want to.
  bool start() {
    NSError *error = nil;
    @try {
      if (!m_engine && !make()) return end(), false;
      if (!m_engine.running && ![m_engine startAndReturnError:&error]) return end(), false;
      if (!m_isPulled) *m_latency = m_engine.outputNode.presentationLatency;
    } @catch (NSException *) {  // (a device that goes away meanwhile)
      return end(), false;
    }
    return true;
  }
  void pause() { [m_engine pause]; }
  void end() {
    if (m_observer) [NSNotificationCenter.defaultCenter removeObserver:m_observer];
    m_observer = nil;
    [m_engine stop];
    m_engine = nil;
  }

  bool pull(float *left, float *right, int count) {
    if (!m_engine.running) return false;
    AVAudioPCMBuffer *buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:m_format
                                                             frameCapacity:count];
    if ([m_engine renderOffline:count toBuffer:buffer
                          error:nil] != AVAudioEngineManualRenderingStatusSuccess)
      return false;
    std::copy_n(buffer.floatChannelData[0], count, left);
    std::copy_n(buffer.floatChannelData[1], count, right);
    return true;
  }

private:
  bool make() {
    m_engine = [[AVAudioEngine alloc] init];
    m_format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:m_rate channels:2];
    if (!m_format) return false;
    if (m_isPulled) {
      if (![m_engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline
                                        format:m_format
                             maximumFrameCount:4096
                                         error:nil])
        return false;
    } else {
#if TARGET_OS_IPHONE
      AVAudioSession *session = AVAudioSession.sharedInstance;
      [session setCategory:AVAudioSessionCategoryPlayback error:nil];
      [session setActive:YES error:nil];
#endif
      // (none: no device. Connecting to it would throw)
      if ([m_engine.outputNode outputFormatForBus:0].sampleRate <= 0) return false;
    }
    const std::shared_ptr<ShellSoundVoice> voice       = m_voice;
    const std::shared_ptr<std::atomic<double>> latency = m_latency;
    mach_timebase_info_data_t base;
    mach_timebase_info(&base);
    const double second     = 1e-9 * base.numer / base.denom;
    AVAudioSourceNode *node = [[AVAudioSourceNode alloc]
        initWithFormat:m_format
           renderBlock:^OSStatus(BOOL *isSilence, const AudioTimeStamp *at, AVAudioFrameCount count,
                                 AudioBufferList *data) {
             float *channels[2];
             const int all = std::min<int>(data->mNumberBuffers, 2);
             for (int c = 0; c < all; ++c) channels[c] = (float *)data->mBuffers[c].mData;
             const UInt64 when =
                 at->mFlags & kAudioTimeStampHostTimeValid ? at->mHostTime : mach_absolute_time();
             *isSilence = !voice->render(channels, all, count, when * second + *latency);
             return noErr;
           }];
    [m_engine attachNode:node];
    [m_engine connect:node to:m_engine.mainMixerNode format:m_format];
    m_engine.mainMixerNode.outputVolume = m_volume;
    return true;
  }
};

class SystemOutput final : public ShellSoundOutput {
  // What the queue's blocks need, however long they take
  struct Shared : std::enable_shared_from_this<Shared> {
    std::mutex mutex;  // against a test that pulls
    std::unique_ptr<Engine> engine;
    unsigned number = 0;  // of the last thing that was asked for
    bool isOn       = false;
    dispatch_queue_t queue;

    // On the queue, and so are all below
    void start(bool isNew, const std::function<std::unique_ptr<Engine>()> &make) {
      if (isNew || !engine) engine = make();
      engine->start();
      watch();
    }
    void watch() {
      if (!engine->isThere()) return;
      const std::weak_ptr<Shared> weak = weak_from_this();
      engine->observe(^{
        const std::shared_ptr<Shared> me = weak.lock();
        if (!me) return;
        // (not from within the notification: the engine may not go there)
        dispatch_async(me->queue, ^{
          std::lock_guard<std::mutex> lock(me->mutex);
          if (!me->engine) return;
          me->engine->end();
          if (!me->isOn) return;
          me->engine->start();
          me->watch();
        });
      });
    }
  };
  const std::shared_ptr<Shared> m_shared = std::make_shared<Shared>();
  std::shared_ptr<ShellSoundVoice> m_voice;
  int m_rate = 0;
  const double m_volume;
  const bool m_isPulled;

  void onQueue(std::function<void(Shared &)> what) {
    const std::shared_ptr<Shared> shared = m_shared;
    const dispatch_block_t block         = ^{
      std::lock_guard<std::mutex> lock(shared->mutex);
      what(*shared);
    };
    if (m_isPulled)
      dispatch_sync(shared->queue, block);
    else
      dispatch_async(shared->queue, block);
  }

public:
  SystemOutput(double volume, bool isPulled) : m_volume(volume), m_isPulled(isPulled) {
    m_shared->queue =
        dispatch_queue_create("sound", dispatch_queue_attr_make_with_qos_class(
                                           DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0));
  }
  ~SystemOutput() override {
    onQueue([](Shared &shared) {
      shared.isOn = false;
      ++shared.number;
      shared.engine.reset();
    });
  }

  void play(const ShellSoundTake &take) override {
    const int rate   = take.track->getSampleRate();
    const bool isNew = !m_voice || rate != m_rate;
    if (isNew) {
      if (m_voice) m_voice->stop();
      m_voice = std::make_shared<ShellSoundVoice>();
      m_rate  = rate;
    }
    m_voice->play(take);
    const std::shared_ptr<ShellSoundVoice> voice = m_voice;
    const double volume                          = m_volume;
    const bool isPulled                          = m_isPulled;
    onQueue([=](Shared &shared) {
      shared.isOn = true;
      ++shared.number;
      shared.start(isNew, [&] {
        return std::unique_ptr<Engine>(new Engine(voice, rate, volume, isPulled));
      });
    });
  }
  void change(const ShellSoundTake &take) override {
    if (m_voice) m_voice->change(take);
  }
  void stop() override {
    if (!m_voice) return;
    m_voice->stop();
    const std::shared_ptr<Shared> all = m_shared;
    onQueue([all](Shared &shared) {
      shared.isOn           = false;
      const unsigned number = ++shared.number;
      dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(idleSeconds * NSEC_PER_SEC)),
                     shared.queue, ^{
                       std::lock_guard<std::mutex> lock(all->mutex);
                       if (all->number == number && all->engine) all->engine->pause();
                     });
    });
  }
  double heard(double now) const override { return m_voice ? m_voice->heard(now) : 0; }

  ShellSoundPull puller() const {
    const std::shared_ptr<Shared> shared = m_shared;
    return [shared](float *left, float *right, int count) {
      std::lock_guard<std::mutex> lock(shared->mutex);
      return shared->engine && shared->engine->pull(left, right, count);
    };
  }
};

}  // namespace

std::unique_ptr<ShellSoundOutput> newSystemSoundOutput(double volume) {
  return std::unique_ptr<ShellSoundOutput>(new SystemOutput(volume, false));
}

std::unique_ptr<ShellSoundOutput> newPulledSoundOutput(ShellSoundPull &pull) {
  std::unique_ptr<SystemOutput> output(new SystemOutput(1, true));
  pull = output->puller();
  return output;
}
