#pragma once

#import <AppKit/AppKit.h>

// The pictures on the buttons, and the only place that knows where they come
// from: the Qt application's SVG files (toonz/icons/dark/tools/20x20), copied
// into the bundle, as stencils in the colour the button has.
// nil: there is none of that name, or it is not understood.
NSImage *ntToolIcon(NSString *name);
// One of them, of the bytes of its file, which is so many points wide and high.
NSImage *ntIconOfSVG(NSData *svg, CGFloat side = 20);

// The same for the eye and the lock of the timeline.
NSImage *ntTimelineIcon(NSString *name);
// And of what plays the scene (toonz/icons/dark/actions/16x16).
NSImage *ntActionIcon(NSString *name);
