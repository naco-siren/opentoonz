#import "ntplayer.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>

@interface NTSystemTime : NSObject <NTPlayerTime>
@end

@implementation NTSystemTime {
  NSTimer *_timer;
}

- (double)now {
  return CACurrentMediaTime();
}

- (void)wakeIn:(double)seconds then:(dispatch_block_t)then {
  [_timer invalidate];
  _timer = [NSTimer timerWithTimeInterval:seconds
                                  repeats:NO
                                    block:^(NSTimer *) {
                                      then();
                                    }];
  // (also while a menu is open)
  [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)sleep {
  [_timer invalidate];
  _timer = nil;
}

@end

//------------------------------------------------------------------------------

@implementation NTPlayer {
  id<NTPlayerCanvas> __weak _canvas;
  id<NTPlayerTime> _time;
  id<NSObject> _activity;
}

- (instancetype)initWithCanvas:(id<NTPlayerCanvas>)canvas {
  return [self initWithCanvas:canvas time:[[NTSystemTime alloc] init]];
}

- (instancetype)initWithCanvas:(id<NTPlayerCanvas>)canvas time:(id<NTPlayerTime>)time {
  if (!(self = [super init])) return nil;
  _canvas = canvas;
  _time   = time;
  return self;
}

- (void)dealloc {
  [self end];
}

- (void)setPlayback:(ShellPlayback *)playback {
  [self stop];
  _playback = playback;
}

- (double)now {
  return _sound ? _sound->time(_time.now) : _time.now;
}

- (BOOL)isPlaying {
  return _playback && _playback->isPlaying();
}

- (void)play:(ShellPlayback::How)how {
  if (!_playback) return;
  if (_playback->isPlaying()) return [self stop];
  _playback->play(how, self.now);
  if (!_playback->isPlaying()) return;
  // (on time also when another program is in front)
  _activity = [NSProcessInfo.processInfo
      beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep |
                               NSActivityLatencyCritical
                        reason:@"The scene is playing"];
  [self goOn];
}

- (void)stop {
  if (_playback && _playback->isPlaying()) _playback->stop();
  [self end];
}

- (void)end {
  [_time sleep];
  if (_playback && !_playback->isPlaying()) [self now];  // (so does the sound)
  if (_activity) [NSProcessInfo.processInfo endActivity:_activity];
  _activity = nil;
}

- (void)goOn {
  // (whoever stopped it)
  if (!self.isPlaying) return [self end];
  const double now = self.now, due = _playback->due() - now;
  // (the time stands still until the sound is heard)
  if (_sound && _sound->isWaiting()) return [self wakeIn:0.004];
  if (due > 0) return [self wakeIn:due];
  if (_canvas.isSeen && !_canvas.isUpToDate) return [self wakeIn:0.002];
  _playback->tick(now);
  if (!self.isPlaying) return [self end];
  [self wakeIn:std::max(0., _playback->due() - self.now)];
}

- (void)wakeIn:(double)seconds {
  NTPlayer *__weak me = self;
  [_time wakeIn:seconds
           then:^{
             [me goOn];
           }];
}

@end
