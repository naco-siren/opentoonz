#pragma once

#import <AppKit/AppKit.h>

// The pictures on the buttons, and the only place that knows where they come
// from: the Qt application's SVG files (toonz/icons/dark/tools/20x20), copied
// into the bundle, as stencils in the colour the button has.
// nil: there is none of that name, or it is not understood.
NSImage *ntToolIcon(NSString *name);
// One of them, of the bytes of its file (20 by 20 points).
NSImage *ntIconOfSVG(NSData *svg);

// The same for the eye and the lock of the timeline.
NSImage *ntTimelineIcon(NSString *name);
