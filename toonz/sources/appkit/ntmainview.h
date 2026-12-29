#pragma once

#import <AppKit/AppKit.h>

@class NTToolBox;

// What is where in the window, and nothing else: the options above, the tools
// on the left, the canvas, and the status line below it.
@interface NTMainView : NSView

- (instancetype)initWithFrame:(NSRect)frame
                      options:(NSView *)options
                        tools:(NTToolBox *)tools
                       canvas:(NSView *)canvas
                       status:(NSView *)status;

@end
