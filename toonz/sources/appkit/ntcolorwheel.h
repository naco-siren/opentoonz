#pragma once

#import <AppKit/AppKit.h>

#include "toonz/viewer/colorwheel.h"

// The wheel of hues and saturations with the triangle of saturations and
// values next to it (toonz/viewer/colorwheel.h). Like NTSlider its action
// comes while the pointer is dragged, and once more when it is let go of.
@interface NTColorWheel : NSControl

@property(nonatomic) ColorWheel::Color color;
@property(nonatomic, readonly) BOOL isDragging;

@end
