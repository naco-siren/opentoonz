#import "ntplayer.h"

#import <QuartzCore/QuartzCore.h>

#import "ntcanvasview.h"

#include <algorithm>

@implementation NTPlayer {
  NTCanvasView *__weak _canvas;
  NSTimer *_timer;
  id<NSObject> _activity;
}

- (instancetype)initWithCanvas:(NTCanvasView *)canvas {
  if (!(self = [super init])) return nil;
  _canvas = canvas;
  return self;
}

- (void)dealloc {
  [self end];
}

- (void)setPlayback:(ShellPlayback *)playback {
  [self stop];
  _playback = playback;
}

- (BOOL)isPlaying {
  return _playback && _playback->isPlaying();
}

- (void)play:(ShellPlayback::How)how {
  if (!_playback) return;
  if (_playback->isPlaying()) return [self stop];
  _playback->play(how, CACurrentMediaTime());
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
  [_timer invalidate];
  _timer = nil;
  if (_activity) [NSProcessInfo.processInfo endActivity:_activity];
  _activity = nil;
}

- (void)goOn {
  // (whoever stopped it)
  if (!self.isPlaying) return [self end];
  const double due = _playback->due() - CACurrentMediaTime();
  if (due > 0) return [self wakeIn:due];
  // (a window that nobody sees is not drawn)
  const bool isSeen = (_canvas.window.occlusionState & NSWindowOcclusionStateVisible) != 0;
  if (isSeen && !_canvas.isUpToDate) return [self wakeIn:0.002];
  _playback->tick(CACurrentMediaTime());
  if (!self.isPlaying) return [self end];
  [self wakeIn:std::max(0., _playback->due() - CACurrentMediaTime())];
}

- (void)wakeIn:(double)seconds {
  NTPlayer *__weak me = self;
  [_timer invalidate];
  _timer = [NSTimer timerWithTimeInterval:seconds
                                  repeats:NO
                                    block:^(NSTimer *) {
                                      [me goOn];
                                    }];
  // (also while a menu is open)
  [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

@end
