#pragma once

#import <Foundation/Foundation.h>

#include "shell/shellplayback.h"
#include "shell/shellsound.h"

// Of a canvas, what the clock has to know.
@protocol NTPlayerCanvas <NSObject>
// All of what is to be seen now is on screen, or on its way there.
@property(nonatomic, readonly) BOOL isUpToDate;
// Not so: it is not drawn either, and nobody waits for it.
@property(nonatomic, readonly) BOOL isSeen;
@end

// What time it is, and a call later.
@protocol NTPlayerTime <NSObject>
- (double)now;
// One at a time: in place of the last one.
- (void)wakeIn:(double)seconds then:(dispatch_block_t)then;
- (void)sleep;
@end

// The clock of a ShellPlayback: has it go on when a frame is due and the
// canvas has all of the one before. What the time was too short for is left
// out.
@interface NTPlayer : NSObject

// It lives longer than this, or is set to nullptr.
@property(nonatomic) ShellPlayback *playback;
// Of that playback, likewise. It is asked what time it is.
@property(nonatomic) ShellSound *sound;

- (instancetype)initWithCanvas:(id<NTPlayerCanvas>)canvas;
// By another clock than the system's: a test's.
- (instancetype)initWithCanvas:(id<NTPlayerCanvas>)canvas time:(id<NTPlayerTime>)time;

// If it plays: stops it.
- (void)play:(ShellPlayback::How)how;
- (void)stop;

@property(nonatomic, readonly) BOOL isPlaying;

@end
