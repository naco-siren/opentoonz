#pragma once

#import <AppKit/AppKit.h>

#include "shell/shellonionskin.h"
#include "shell/shelltimeline.h"
#include "shell/shelltimelinelayout.h"

// The timeline: the layers on the left, each with its eye and its lock, their
// cells on the right and the ruler above them (section 9.8 of
// doc/nexttoonz_native_shell_tools.md).
@interface NTTimelinePanel : NSView

// It lives longer than this, or is set to nullptr.
@property(nonatomic) ShellTimeline *timeline;
@property(nonatomic) ShellOnionSkin *onionSkin;

// How high it is: the ruler, six layers and, where the system shows one all
// the time, a scroller.
@property(nonatomic, readonly) CGFloat height;

// The timeline says so.
- (void)changed:(ShellTimeline::Change)change;
- (void)onionSkinChanged;

// Scrolls to the current cell.
- (void)reveal;

// (Its property menu is what the cells show at a click with the right button.)
@property(nonatomic) NSMenu *rulerMenu;

// For who presses on it from outside.
@property(nonatomic, readonly) NSControl *cells, *ruler;
@property(nonatomic, readonly) ShellTimelineLayout places;
@property(nonatomic, readonly) NSRect seen;  // of the cells
@property(nonatomic, readonly) NSPopover *opacity;  // of a mark, while it is open

@end
