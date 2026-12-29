#pragma once

#import <AppKit/AppKit.h>

#include "shell/shelltooloptions.h"

// The options of the current tool in a row, made from ShellToolOptions'
// table of the system's own controls. What does not fit is scrolled to,
// with a wheel or the two arrows that are there then.
@interface NTOptionsBar : NSView

// It lives longer than this, or is set to nullptr.
@property(nonatomic) ShellToolOptions *options;

// Something was typed in, or not after all: the keys are the canvas's again.
@property(nonatomic, copy) void (^typed)(void);

// The options say so.
- (void)changed:(ShellToolOptions::Change)change;

@end
