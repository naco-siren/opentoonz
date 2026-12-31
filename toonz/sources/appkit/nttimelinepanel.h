#pragma once

#import <AppKit/AppKit.h>

#import "ntimport.h"
#import "ntplayer.h"

#include "shell/shelllayers.h"
#include "shell/shellonionskin.h"
#include "shell/shelltimeline.h"
#include "shell/shelltimelinelayout.h"

// The timeline: the layers on the left, each with its eye and its lock and a
// name to take it by, their cells on the right and the ruler above them (section 9.8 of
// doc/nexttoonz_native_shell_tools.md).
@interface NTTimelinePanel : NSView

// They live longer than this, or are set to nullptr.
@property(nonatomic) ShellTimeline *timeline;
@property(nonatomic) ShellLayers *layers;
@property(nonatomic) ShellOnionSkin *onionSkin;
@property(nonatomic) NTPlayer *player;

// Whom files are given to that are dropped on the cells: the one they were
// dropped on is the current one then.
@property(nonatomic, weak) id<NTImporting> importing;

// How high it is: the ruler, six layers and, where the system shows one all
// the time, a scroller.
@property(nonatomic, readonly) CGFloat height;

// The timeline says so.
- (void)changed:(ShellTimeline::Change)change;
- (void)onionSkinChanged;
- (void)playbackChanged;

// How wide a frame is, in points.
@property(nonatomic) double frameWidth;
// For that; whoever has the panel puts it below the headers.
@property(nonatomic, readonly) NSSlider *zoom;
@property(nonatomic, readonly) CGFloat headerWidth;

// Scrolls to the current cell.
- (void)reveal;

// Another name for the layer whose menu was asked for last.
- (void)renameLayer;
// A name was typed in, or left as it was: the keys are somebody else's again.
@property(nonatomic, copy) void (^typed)(void);

// (Its property menu is what the cells show at a click with the right button.)
@property(nonatomic) NSMenu *layerMenu;
@property(nonatomic) NSMenu *rulerMenu;
@property(nonatomic, readonly) int menuRow;  // the frame that one was asked for at

// For who presses on it from outside.
@property(nonatomic, readonly) NSControl *cells, *ruler;
- (NSView *)headerOf:(int)column;  // nil: it is not seen
@property(nonatomic, readonly) ShellTimelineLayout places;
@property(nonatomic, readonly) NSRect seen;  // of the cells
@property(nonatomic, readonly) NSPopover *opacity;  // of a mark, while it is open

@end
