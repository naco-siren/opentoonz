#pragma once

#import <AppKit/AppKit.h>

#include "traster.h"

// Pixels of the core's as a picture for the views, with a copy of its own; nil:
// there are none. On the screen of that window they get the numbers they have,
// as those of the canvas do, whose layer matches no colours either.
NSImage *ntPicture(const TRaster32P &pixels, NSSize size, NSWindow *window);

// The same for one colour.
NSColor *ntColor(const TPixel32 &color, NSWindow *window);
