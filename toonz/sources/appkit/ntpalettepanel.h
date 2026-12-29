#pragma once

#import <AppKit/AppKit.h>

#include "shell/shellpalette.h"

// The palette of the current level: one of its pages as a list of styles, and
// below it the colour of the current one, as a wheel and as numbers.
@interface NTPalettePanel : NSView

// It lives longer than this, or is set to nullptr.
@property(nonatomic) ShellPalette *palette;

// Something was typed in, or not after all: the keys are the canvas's again.
@property(nonatomic, copy) void (^typed)(void);

// The palette says so.
- (void)changed:(ShellPalette::Change)change;

@end
