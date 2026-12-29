#pragma once

#import <AppKit/AppKit.h>

// The system's, and it says when it has been let go of: its action comes once
// more then, with isDragging NO.
@interface NTSlider : NSSlider
@property(nonatomic) BOOL isDragging;
@end
