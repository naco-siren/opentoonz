#pragma once

#import <AppKit/AppKit.h>

#include <string>

// A button for each of ntTools(), one below the other, and beside each other
// in as many columns as the height asks for.
@interface NTToolBox : NSView

// \p use is called with the place of a tool in ntTools().
- (instancetype)initWithUse:(void (^)(int tool))use;

- (CGFloat)widthForHeight:(CGFloat)height;

// The tool that is current.
- (void)setTool:(const std::string &)name;

@end
