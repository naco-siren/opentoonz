#pragma once

#import <AppKit/AppKit.h>

@class NTTimelinePanel;
@class NTToolBox;

// What is where in the window, and nothing else: the options above, the tools
// on the left, the canvas and the timeline below it, the palette on the right,
// and the status line at the bottom.
@interface NTMainView : NSView

- (instancetype)initWithFrame:(NSRect)frame
                      options:(NSView *)options
                        tools:(NTToolBox *)tools
                       canvas:(NSView *)canvas
                     timeline:(NTTimelinePanel *)timeline
                      palette:(NSView *)palette
                       status:(NSView *)status;

@end
