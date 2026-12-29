#pragma once

#import <AppKit/AppKit.h>

@class NTToolBox;

// What is where in the window, and nothing else: the options above, the tools
// on the left, the canvas, the palette on the right, and the status line below.
@interface NTMainView : NSView

- (instancetype)initWithFrame:(NSRect)frame
                      options:(NSView *)options
                        tools:(NTToolBox *)tools
                       canvas:(NSView *)canvas
                      palette:(NSView *)palette
                       status:(NSView *)status;

@end
