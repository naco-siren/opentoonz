#pragma once

#import <AppKit/AppKit.h>

class NTTileRenderer;
class ShellViewport;

// The canvas in a window: shows the viewport's picture through a Metal layer
// and turns AppKit's events into the tools', here and nowhere else (section 7
// of doc/nexttoonz_native_shell_tools.md).
@interface NTCanvasView : NSView

// \p renderer has the viewport's tiles. Both live longer than the view.
- (instancetype)initWithFrame:(NSRect)frame renderer:(NTTileRenderer *)renderer;

@property(nonatomic) ShellViewport *viewport;

// All of what is to be seen now is on screen, or on its way there.
@property(nonatomic, readonly) BOOL isUpToDate;

// Tiles that were waited for are there.
- (void)tilesAreReady;

// To be drawn again, when so much time has passed since the last such call.
- (void)redrawIn:(double)seconds;

// What the arrow keys do when the tool does not want them.
@property(nonatomic, copy) void (^stepFrame)(int by);
@property(nonatomic, copy) void (^stepColumn)(int by);

// The cursor of ToolCursor's number over the view.
- (void)setToolCursor:(int)number;

@end
