// Hands and eyes for an application that is compared from the outside.
//
// A small library put into the sandboxed application. It does three things:
//   - makes input events (mouse, keys) and performs accessibility actions;
//   - takes pictures of the application's own windows;
//   - reads the accessibility tree.
// It knows the system's frameworks only. It must never know the application:
// no header, symbol or class of OpenToonz or Qt, no looking up of any by name
// (build.py refuses to build it then). What these three do not show is to be
// seen in the saved files and the pictures. So one binary serves the official
// release, our builds and, later, the AppKit version.
//
// Of the menu bar it reads the application's own menus only, never the
// system's first one: that names the documents and servers the person at the
// machine used last. ownMenus() is the only way to the menu bar; build.py tries it
// on a small application every time, and refuses the library otherwise.
//
// Besides, it keeps the application out of the way of the person at the
// machine, and fit to be driven from behind other windows. This list is
// complete; anything to add to it is a decision (doc/nexttoonz_core_noqt.md,
// section 10):
//   - no Dock icon, and the focus is given back;
//   - the clipboard is its own;
//   - panels stay on the screen while the application is not in front;
//   - a window is told that it has the keyboard when it gets a key;
//   - a crash leaves its stack in the log and ends the process at once,
//     without the dialogs of the system and of the application.
//
// Commands come as lines on the FIFO HANDS_IN, fields separated by tabs; every
// one is answered by a line of JSON on the FIFO HANDS_OUT. Coordinates are in
// points from the top left of a window's content (without the title bar).

#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <execinfo.h>
#import <signal.h>
#import <stdio.h>
#import <stdlib.h>
#import <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // the accessibility calls Qt 5 answers to

// The SDK no longer declares it; the system still has it, and for the windows
// of one's own process it needs no permission.
extern CGImageRef windowPicture(CGRect, uint32_t option, uint32_t window, uint32_t imageOption)
    __asm("_CGWindowListCreateImage");

// Qt gets at the clipboard by PasteboardCreate: it gets one of its own.
// (An AppKit application asks NSPasteboard; that is still to be done.)
static int ownClipboard;
static OSStatus ownPasteboard(CFStringRef name, PasteboardRef *ref) {
  if (name && CFEqual(name, kPasteboardClipboard)) {
    ++ownClipboard;
    name = kPasteboardUniqueName;
  }
  return PasteboardCreate(name, ref);
}
__attribute__((used, section("__DATA,__interpose"))) static struct {
  const void *with, *what;
} interposed[] = {{(const void *)ownPasteboard, (const void *)PasteboardCreate}};

static FILE *out;
static NSRunningApplication *before;             // who had the focus
static double activeSince, activeTotal;          // how long we had it
static NSMutableArray *elements;                 // of the last tree, by number

static double now(void) { return NSProcessInfo.processInfo.systemUptime; }

static BOOL onMain(void (^what)(void)) {
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  NSArray *modes = @[(id)kCFRunLoopCommonModes, NSModalPanelRunLoopMode, NSEventTrackingRunLoopMode];
  CFRunLoopPerformBlock(CFRunLoopGetMain(), (__bridge CFTypeRef)modes, ^{
    @autoreleasepool { what(); }
    dispatch_semaphore_signal(done);
  });
  CFRunLoopWakeUp(CFRunLoopGetMain());
  return dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 60 * NSEC_PER_SEC)) == 0;
}

// ---- windows

static NSWindow *windowOf(NSInteger number) {
  for (NSWindow *w in NSApp.windows)
    if (w.windowNumber == number) return w;
  return nil;
}

static NSRect contentOf(NSWindow *w) { return [w contentRectForFrameRect:w.frame]; }

static NSArray *windows(void) {
  NSMutableArray *all = [NSMutableArray array];
  for (NSWindow *w in NSApp.windows) {
    if (!w.visible || w.frame.size.width < 2) continue;
    // A panel is off the screen while its application is not in front, which
    // ours never is: without this there is no picture of one.
    if (w.hidesOnDeactivate) {
      w.hidesOnDeactivate = NO;
      if (![w isOnActiveSpace] || !(w.occlusionState & NSWindowOcclusionStateVisible)) [w orderFrontRegardless];
    }
    NSRect f = w.frame, c = contentOf(w);
    [all addObject:@{@"id": @(w.windowNumber), @"title": w.title ?: @"", @"size": @[@(c.size.width), @(c.size.height)],
                     @"bar": @(f.size.height - c.size.height), @"scale": @(w.backingScaleFactor),
                     @"modal": @(NSApp.modalWindow == w), @"level": @(w.level)}];
  }
  return all;
}

static NSImageRep *picture(NSInteger number) {
  CGImageRef i = windowPicture(CGRectNull, 8 /* this window */, (uint32_t)number, 1 | 8 /* no shadow, full size */);
  if (!i) return nil;
  NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithCGImage:i];
  CGImageRelease(i);
  return r;
}

// ---- the accessibility tree

static id attribute(id e, NSString *name) {
  @try {
    if ([e respondsToSelector:@selector(accessibilityAttributeNames)] &&
        [[e accessibilityAttributeNames] containsObject:name])
      return [e accessibilityAttributeValue:name];
    // Qt's elements answer to the calls without saying that they are NSAccessibility.
    id<NSAccessibility> a = e;
#define ASK(attributeName, call) \
  if (name == attributeName) return [e respondsToSelector:@selector(call)] ? a.call : nil
    ASK(NSAccessibilityRoleAttribute, accessibilityRole);
    ASK(NSAccessibilityTitleAttribute, accessibilityTitle);
    ASK(NSAccessibilityDescriptionAttribute, accessibilityLabel);
    ASK(NSAccessibilityValueAttribute, accessibilityValue);
    ASK(NSAccessibilityChildrenAttribute, accessibilityChildren);
#undef ASK
    if (name == NSAccessibilityEnabledAttribute && [e respondsToSelector:@selector(isAccessibilityEnabled)])
      return @(a.accessibilityEnabled);
    if ([e respondsToSelector:@selector(accessibilityFrame)]) {
      NSRect f = a.accessibilityFrame;
      if (name == NSAccessibilityPositionAttribute) return [NSValue valueWithPoint:f.origin];
      if (name == NSAccessibilitySizeAttribute) return [NSValue valueWithSize:f.size];
    }
  } @catch (NSException *x) {
  }
  return nil;
}

static NSString *text(id v) {
  if (!v) return @"";
  if ([v isKindOfClass:NSAttributedString.class]) v = [v string];
  return [v description];
}

// The application's own menus in the menu bar. Nothing of the first item is
// asked for, not even its name; the others have to be the main menu, by number
// and by title (but for the application's own menu, whose title the system
// makes), or none is read at all.
static NSArray *ownMenus(void) {
  NSArray *all = attribute(attribute(NSApp, NSAccessibilityMenuBarAttribute), NSAccessibilityChildrenAttribute);
  NSArray<NSMenuItem *> *own = NSApp.mainMenu.itemArray;
  if (!own.count || all.count != own.count + 1) return nil;
  all = [all subarrayWithRange:NSMakeRange(1, own.count)];
  for (NSUInteger i = 1; i < own.count; ++i) {
    NSString *title = text(attribute(all[i], NSAccessibilityTitleAttribute));
    if (![title isEqual:own[i].title] && ![title isEqual:own[i].submenu.title]) return nil;
  }
  return all;
}

// window: whose content the positions are from (nil: a menu, without any)
static NSDictionary *tree(id e, NSWindow *window, int depth) {
  NSMutableDictionary *d = [NSMutableDictionary dictionary];
  d[@"n"] = @(elements.count);
  [elements addObject:e];
  d[@"role"] = text(attribute(e, NSAccessibilityRoleAttribute));
  NSString *title = text(attribute(e, NSAccessibilityTitleAttribute));
  NSString *label = text(attribute(e, NSAccessibilityDescriptionAttribute));
  NSString *value = text(attribute(e, NSAccessibilityValueAttribute));
  if (title.length) d[@"title"] = title;
  if (label.length) d[@"label"] = label;
  if (value.length) d[@"value"] = value;
  id enabled = attribute(e, NSAccessibilityEnabledAttribute);
  if (enabled && ![enabled boolValue]) d[@"disabled"] = @YES;
  if (window) {
    id p = attribute(e, NSAccessibilityPositionAttribute), z = attribute(e, NSAccessibilitySizeAttribute);
    if (p && z) {
      NSRect c = contentOf(window);
      NSPoint at = [p pointValue];
      NSSize size = [z sizeValue];
      d[@"box"] = @[@(at.x - c.origin.x), @(NSMaxY(c) - at.y - size.height), @(size.width), @(size.height)];
    }
  }
  NSArray *children = attribute(e, NSAccessibilityChildrenAttribute);
  if (children.count && depth < 40) {
    NSMutableArray *kids = [NSMutableArray array];
    for (id k in children) [kids addObject:tree(k, window, depth + 1)];
    d[@"children"] = kids;
  }
  return d;
}

// ---- input

static void mouseAt(double when, NSInteger number, NSEventType type, double x, double y, int clicks, NSUInteger modifiers) {
  NSWindow *w = windowOf(number);
  if (!w) return;
  NSRect c = contentOf(w);
  NSPoint at = NSMakePoint(x + c.origin.x - w.frame.origin.x, NSMaxY(c) - y - w.frame.origin.y);
  [NSApp postEvent:[NSEvent mouseEventWithType:type location:at modifierFlags:modifiers timestamp:when windowNumber:number
                                       context:nil eventNumber:0 clickCount:clicks
                                      pressure:type == NSEventTypeLeftMouseUp || type == NSEventTypeMouseMoved ? 0 : 1]
           atStart:NO];
}

static void mouse(NSInteger number, NSEventType type, double x, double y, int clicks, NSUInteger modifiers) {
  mouseAt(now(), number, type, x, y, clicks, modifiers);
}

// Until the application has taken the mouse events so far: a press may make a
// level, and what waits meanwhile would come to the application in one go.
static void taken(void) {
  __block BOOL waiting = YES;
  for (int i = 0; waiting && i < 500; ++i) {
    usleep(5000);
    if (!onMain(^{
          waiting = [NSApp nextEventMatchingMask:NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged | NSEventMaskMouseMoved
                                       untilDate:nil inMode:NSDefaultRunLoopMode dequeue:NO] != nil;
        })) return;
  }
}

static void key(NSInteger number, NSString *characters, int code, NSUInteger modifiers, BOOL menus) {
  // A key with Command works as for an application in front. The others NSApp
  // gives to the window that has the keyboard, which ours never is. So they
  // go the same way by hand: first to the menus, then to the window, which is
  // told that it has the keyboard. The real focus stays where it is.
  NSWindow *w = modifiers & NSEventModifierFlagCommand || NSApp.keyWindow ? nil : [NSApp windowWithWindowNumber:number];
  if (w) [NSNotificationCenter.defaultCenter postNotificationName:NSWindowDidBecomeKeyNotification object:w];
  for (int up = 0; up < 2; ++up) {
    NSEvent *e = [NSEvent keyEventWithType:up ? NSEventTypeKeyUp : NSEventTypeKeyDown location:NSZeroPoint
                             modifierFlags:modifiers timestamp:now() windowNumber:number context:nil
                                characters:characters charactersIgnoringModifiers:characters isARepeat:NO
                                   keyCode:(unsigned short)code];
    if (!w) [NSApp postEvent:e atStart:NO];
    else dispatch_async(dispatch_get_main_queue(), ^{
      if (e.type == NSEventTypeKeyUp || !menus || ![NSApp.mainMenu performKeyEquivalent:e]) [w sendEvent:e];
    });
  }
}

// ---- commands

static id run(NSArray<NSString *> *a) {
  NSString *what = a[0];
  __block id reply = @{};
  __block BOOL answered = YES;
  NSInteger window = a.count > 1 ? a[1].integerValue : 0;
  double (^number)(NSUInteger) = ^double(NSUInteger i) { return i < a.count ? a[i].doubleValue : 0; };

  if ([what isEqual:@"windows"]) {
    answered = onMain(^{ reply = @{@"windows": windows(), @"active": @(NSApp.active), @"activeSeconds": @(activeTotal + (activeSince ? now() - activeSince : 0)),
                                   @"ownClipboard": @(ownClipboard), @"pid": @(getpid())}; });
  } else if ([what isEqual:@"tree"]) {  // tree <window>; 0: the application's own menus
    answered = onMain(^{
      elements = [NSMutableArray array];
      if (window) {
        NSWindow *w = windowOf(window);
        reply = w ? tree(w, w, 0) : @{@"error": @"nothing there"};
        return;
      }
      NSArray *menus = ownMenus();
      NSMutableArray *kids = [NSMutableArray array];
      for (id m in menus) [kids addObject:tree(m, nil, 1)];
      reply = menus ? @{@"role": @"AXMenuBar", @"children": kids} : @{@"error": @"the menu bar is not one menu of the system's and then the application's own"};
    });
  } else if ([what isEqual:@"press"]) {  // press <element of the last tree>
    answered = onMain(^{
      id e = window >= 0 && window < (NSInteger)elements.count ? elements[window] : nil;
      if (!e) { reply = @{@"error": @"no such element"}; return; }
      // after the answer: it may open a dialog, and come back only when that closes
      dispatch_async(dispatch_get_main_queue(), ^{
        if ([e respondsToSelector:@selector(accessibilityPerformAction:)]) [e accessibilityPerformAction:NSAccessibilityPressAction];
        else [(id<NSAccessibility>)e accessibilityPerformPress];
      });
    });
  } else if ([what isEqual:@"place"]) {  // place <window> x y width height, of the content, from the bottom left
    answered = onMain(^{
      NSWindow *w = windowOf(window);
      [w setFrame:[w frameRectForContentRect:NSMakeRect(number(2), number(3), number(4), number(5))] display:YES];
      reply = @{@"windows": windows()};
    });
  } else if ([what isEqual:@"mouse"]) {  // mouse <window> <modifiers> x y [x y ...]: press, through all of them, release
    NSUInteger last = a.count - 2, modifiers = (NSUInteger)number(2);
    answered = onMain(^{ mouse(window, NSEventTypeMouseMoved, number(3), number(4), 0, modifiers); });
    usleep(40000);
    onMain(^{ mouse(window, NSEventTypeLeftMouseDown, number(3), number(4), 1, modifiers); });
    taken();
    usleep(40000);
    for (NSUInteger i = 5; i <= last; i += 2)
      for (int k = 1; k <= 10; ++k) {
        double x = number(i - 2) + (number(i) - number(i - 2)) * k / 10;
        double y = number(i - 1) + (number(i + 1) - number(i - 1)) * k / 10;
        onMain(^{ mouse(window, NSEventTypeLeftMouseDragged, x, y, 1, modifiers); });
        taken();
        usleep(30000);  // (OpenToonz drops moves that come within 10 ms: no point may be left to chance)
      }
    onMain(^{ mouse(window, NSEventTypeLeftMouseUp, number(last), number(last + 1), 1, modifiers); });
  } else if ([what isEqual:@"late"]) {  // late <window> <modifiers> x y [x y ...]: the same, but all of it reaches the
    // application at once, as after a moment it was busy in; each event has the time at which the hand was there
    NSUInteger last = a.count - 2, modifiers = (NSUInteger)number(2), moves = (last - 3) / 2 * 10;
    answered = onMain(^{
      double start = now() - .03 * (moves + 2);
      mouseAt(start, window, NSEventTypeLeftMouseDown, number(3), number(4), 1, modifiers);
      for (NSUInteger k = 1; k <= moves; ++k) {
        NSUInteger i = 5 + (k - 1) / 10 * 2;
        double part = ((k - 1) % 10 + 1) / 10.;
        mouseAt(start + .03 * k, window, NSEventTypeLeftMouseDragged, number(i - 2) + (number(i) - number(i - 2)) * part,
                number(i - 1) + (number(i + 1) - number(i - 1)) * part, 1, modifiers);
      }
      mouseAt(start + .03 * (moves + 1), window, NSEventTypeLeftMouseUp, number(last), number(last + 1), 1, modifiers);
    });
  } else if ([what isEqual:@"key"]) {  // key <window> <characters> <key code> <modifiers> [text]: text does not go to the menus
    answered = onMain(^{ key(window, a[2], a[3].intValue, (NSUInteger)a[4].longLongValue, a.count < 6); });
  } else if ([what isEqual:@"settle"]) {  // settle <seconds> <quiet>: until no window changes for that long
    double end = now() + number(1), quietSince = now();
    __block NSString *seen = nil;
    reply = @{@"settled": @NO};
    while (now() < end) {
      __block NSString *state = nil;
      if (!onMain(^{
            NSMutableString *s = [NSMutableString string];
            for (NSDictionary *w in windows()) {
              NSBitmapImageRep *r = (NSBitmapImageRep *)picture([w[@"id"] integerValue]);
              NSData *pixels = [NSData dataWithBytesNoCopy:r.bitmapData length:r.bytesPerRow * r.pixelsHigh freeWhenDone:NO];
              uint64_t h = 1469598103934665603ull;
              const uint8_t *p = pixels.bytes;
              for (NSUInteger i = 0; i + 8 <= pixels.length; i += 8) h = (h ^ *(const uint64_t *)(p + i)) * 1099511628211ull;
              [s appendFormat:@"%@ %llx;", w[@"id"], h];
            }
            state = s;
          })) break;
      if (![state isEqual:seen]) { seen = state; quietSince = now(); }
      else if (now() - quietSince >= number(2)) { reply = @{@"settled": @YES}; break; }
      usleep(100000);
    }
  } else if ([what isEqual:@"picture"]) {  // picture <window> <png>
    answered = onMain(^{
      NSBitmapImageRep *r = nil;
      for (int i = 0; !r && i < 50; ++i) {  // (a window that has just come has none yet)
        if (i) [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        r = (NSBitmapImageRep *)picture(window);
      }
      BOOL ok = [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:a[2] atomically:YES];
      reply = ok ? @{@"size": @[@(r.pixelsWide), @(r.pixelsHigh)]} : @{@"error": @"no picture"};
    });
  } else {
    reply = @{@"error": [@"unknown command " stringByAppendingString:what]};
  }
  return answered ? reply : @{@"error": @"the application does not answer"};
}

static void say(id reply) {
  NSData *d = [NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
  fwrite(d.bytes, 1, d.length, out);
  fputc('\n', out);
  fflush(out);
}

static void crashed(int which) {
  static const char what[] = "\nHANDS: the application crashed, signal ";
  char number[] = {(char)('0' + which / 10), (char)('0' + which % 10), '\n'};
  (void)!write(2, what, sizeof what - 1);
  (void)!write(2, number, sizeof number);
  void *stack[64];
  backtrace_symbols_fd(stack, backtrace(stack, 64), 2);
  _exit(80 + which);
}

// Again and again: the application has a handler of its own.
static void watchForCrashes(void) {
  static const int all[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
  for (unsigned i = 0; i < sizeof all / sizeof *all; ++i) signal(all[i], crashed);
}

static void keepOutOfTheWay(void) {
  [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
  NSNotificationCenter *c = NSNotificationCenter.defaultCenter;
  void (^came)(void) = ^{
    activeSince = now();
    [before activateWithOptions:NSApplicationActivateIgnoringOtherApps];
  };
  [c addObserverForName:NSApplicationDidBecomeActiveNotification object:nil queue:nil usingBlock:^(NSNotification *n) { came(); }];
  [c addObserverForName:NSApplicationDidResignActiveNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
    if (activeSince) activeTotal += now() - activeSince;
    activeSince = 0;
  }];
  if (NSApp.active) came();
}

__attribute__((constructor)) static void begin(void) {
  const char *in = getenv("HANDS_IN"), *to = getenv("HANDS_OUT");
  if (!in || !to) return;
  unsetenv("DYLD_INSERT_LIBRARIES");  // not for the programs it starts
  before = NSWorkspace.sharedWorkspace.frontmostApplication;
  NSString *inPath = @(in), *outPath = @(to);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    out = fopen(outPath.UTF8String, "w");
    FILE *commands = fopen(inPath.UTF8String, "r");
    if (!out || !commands) _exit(3);
    while (!NSApp) usleep(10000);
    onMain(^{ keepOutOfTheWay(); });
    say(@{@"ready": @YES});
    char *line = NULL;
    size_t room = 0;
    ssize_t n;
    while ((n = getline(&line, &room, commands)) > 0) @autoreleasepool {
      NSString *s = [[[NSString alloc] initWithBytes:line length:n encoding:NSUTF8StringEncoding]
          stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet];
      if ([s isEqual:@"end"]) break;
      watchForCrashes();
      if (s.length) say(run([s componentsSeparatedByString:@"\t"]));
    }
    _exit(0);  // without saving settings
  });
}
