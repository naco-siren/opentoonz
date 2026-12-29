#pragma once

#import <AppKit/AppKit.h>

#include "shell/shellplayback.h"

@class NTCanvasView;

// The clock of a ShellPlayback: has it go on when a frame is due and the
// canvas has all of the one before. What the time was too short for is left
// out.
@interface NTPlayer : NSObject

// It lives longer than this, or is set to nullptr.
@property(nonatomic) ShellPlayback *playback;

- (instancetype)initWithCanvas:(NTCanvasView *)canvas;

// If it plays: stops it.
- (void)play:(ShellPlayback::How)how;
- (void)stop;

@property(nonatomic, readonly) BOOL isPlaying;

@end
