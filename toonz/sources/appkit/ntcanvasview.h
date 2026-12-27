#pragma once

#import <AppKit/AppKit.h>

class ShellViewport;

// The canvas in a window: shows the viewport's picture through a Metal layer
// and turns AppKit's events into the tools', here and nowhere else (section 7
// of doc/nexttoonz_native_shell_tools.md).
@interface NTCanvasView : NSView

// Lives longer than the view.
@property(nonatomic) ShellViewport *viewport;

// What the arrow keys do when the tool does not want them.
@property(nonatomic, copy) void (^stepFrame)(int by);
@property(nonatomic, copy) void (^stepColumn)(int by);

// The cursor of ToolCursor's number over the view.
- (void)setToolCursor:(int)number;

@end
