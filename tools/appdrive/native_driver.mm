// The driver of driver.mm for the application without Qt (NextToonzNative,
// doc/nexttoonz_native_shell_tools.md, 7.7): reads the same steps, those of
// them it has, builds NSEvents and gives them to the canvas view as AppKit
// would, and writes the drawings and the xsheet after each step in the same
// words. native.py puts the two logs side by side. Compiled by it into a
// library that is loaded into the program; nothing of it is in the program.
//
//   import, duplicate, scene, current, tool, option, pref, press, hover, double, key, undo, redo,
//   saveall, style, newstyle, newpage, namestyle, namepage, color, wheel,
//   newlevel, newdefault, cells, columns, movecolumns, namecolumn, expression,
//   extend, move, point, grab, toggle, lock, flip, do (the commands that the
//   timeline and the layers have), answer, mark, opacity, ruler, range, played, and
//   these of its own:
//   menu <title>              what the item of the menu bar does
//   menus                     all of the menu bar, as it is now
//   again                     the program is started once more with the same
//                             settings (native.py); a scene has to follow
//   killed                    kill -9, which has to be the last step before that
//   copy                      what is not saved is copied now, for recovering it
//   copies                    how many such copies there are, and of how many
//                             drawings; without the time, which is another one
//   reply <button>            how the next question is answered (else: the
//                             first button)
//   file <name>               what the next file panel gives (else: Cancel)
//                             (several, for a panel that takes them)
//   remove <name>             a file of the work folder
//   carry canvas|<row>,<column> <file>...
//                             the same with the Mac's own pointer (brix); not
//                             let go of over a window that is not ours
//   grow <file> <megabytes>   so large, with nothing behind what it was
//   drop canvas|<row>,<column> <file>...
//                             files of the work folder, dragged from elsewhere;
//                             "over" instead of "drop": not let go of
//   files <folder>            what is in a folder of the project, hidden files too
//   size <w> <h>, view        the size of the canvas and the line below it, 24
//                             points high; the canvas's size and view
//   middle                    from the middle again, as at the start: "size"
//                             keeps the view, and that of the start depends on
//                             how large the window was
//   window [<x> <y> <w> <h>]  where the window is, and which way to show a zoom
//                             is ticked; with numbers it goes there first
//   resizing <times>          seen, to and fro; the memory after
//   click <control>, twice <control>, choose <list>=<number>, slide <slider>=<from>,<to>,
//   drag <control>=<x>,<y>,<x>,<y>  (from and to, in parts of its size)
//   hand <control>=<x>,<y>,<x>,<y>, hand <slider>=<from>,<to>
//                             the same with the Mac's own pointer (brix)
//   type <field>=<text>       with the panels, by the names that VoiceOver
//                             says: events for the program as the system sends
//                             them, for which it has to be in front and take
//                             the focus. What the control then says is the
//                             answer; Return ends what is typed,
//                             or Escape when it ends in ^[
//   says <control>            only that
//   note <name>               what is written there, that cannot be changed
//   until <control>           waits until it is there, for a minute at most
//                             (all of these in the form over the window, while
//                             there is one)
//   ruler_drag <row>...       down on the timeline's ruler at the first of the
//   cells_drag <keys> <row,column>...
//                             frames, through the others, up; or on its cells
//   grip_drag <keys> <row,column>...
//                             the same from the upper edge of the first one,
//                             where they are taken hold of
//   tab_drag end|start <row>...
//                             from the tab beside what is selected
//   mark_drag fixed|moving <row>...
//                             the same on the ruler, above the numbers: the
//                             marks of the onion skin
//                             (or range: the ends of what is played)
//   mark_twice                a double click there, at the current frame
//   mark_point fixed|moving|numbers <row>
//                             the pointer comes there: what the ruler advises
//   mark_right fixed|moving|numbers <row>
//                             a click with the right button: the menu, or how
//                             much is seen of the mark there
//   pick <title>              of the menu of the ruler, as it was asked for last
//   quiet <step>              what it changes is told after the next one: of a
//                             scene that plays nobody knows which frame it is at
//   ended                     waits until it no longer plays by itself
//   playing <seconds>         round and round by the program's own clock, and
//                             how well it kept up, on standard error
//   keeps_up <seconds>        the same, and only whether frames were left out
//   slow <milliseconds>       every tile takes so much longer to draw; 0: no more
//   cover 1|0                 another window over all of this one
//   pinch_line <factor> <row> the timeline, with two fingers over that frame
//   wheel_line <lines> <row>  the same with the wheel and the command key
//   mark_opacity <percent>|auto
//                             chosen where that is shown
//   held <name> grip_drag ...
//                             a drag, and a picture before the button comes up
//   field <name>              a click in a field, which then has the keyboard
//   hit <key> <keys>          a key of the system's keyboard: the canvas has them
//   right <row,column>        what a click with the right button offers there
//   layer_drag <keys> <column>...
//                             down on the name of the first layer, through the
//                             others, up
//   layer_twice <column>      a double click on its name; what is typed then:
//                             type Layer Name=<text>
//   layer_right <column>      what a click with the right button offers there
//   line                      what the timeline shows of itself
//   dark <0|1>                the system's dark appearance, or the light one
//   line_times <layers> <frames>
//                             how long it takes when it shows so many: on
//                             standard error. They stay in the scene
//   sample <seconds> <name>   where the program is meanwhile, every millisecond,
//                             in <name>.txt beside the pictures
//   look <name>               a picture of the window
//   glance <dx> <dy> <factor> <name>
//                             the same, of the first frame after the view has
//                             moved by so many points and been zoomed
//   pan <points> <steps>, stroke <points> <steps>, zoom <percent> <steps>,
//   option_drag <percent> <steps>, color_drag <percent> <steps>,
//                             (the slider Size Max, or Red, to and fro)
//   marks <count> <steps>,    (marks of the onion skin come and go, as many)
//   watch <0|1>               with these also: how many pictures of the canvas
//                             the window server had
//   frames <count> <steps>,   how long the frames took, on standard error; the
//   play <count> <steps> <a second>
//                             last two go round so many frames, the one as
//                             fast as they come, the other so many a second,
//                             and all seven say how long it was until the
//                             picture was all there

#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>

#include "seen.h"

#import "ntappdelegate.h"
#import "ntcanvasview.h"
#import "ntpalettepanel.h"
#import "nttimelinepanel.h"

#include "shell/shellrecovery.h"
#include "shell/shellapplication.h"
#include "shell/shellonionskin.h"
#include "shell/shellplayback.h"
#include "shell/shelltimeline.h"
#include "shell/shellviewport.h"
#include "tdoubleparam.h"
#include "tdoublekeyframe.h"
#include "tests/unit/toonzlib/scene_canonical.h"
#include "palette.h"

#include "tools/tool.h"

#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toutputproperties.h"
#include "toonz/tcommandtable.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tstageobject.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "tproperty.h"
#include "trasterimage.h"
#include "tstream.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mach/mach.h>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <regex>
#include <csignal>
#include <string>
#include <thread>
#include <vector>

@interface NTAppDelegate (Actions)
- (void)undoLast:(id)sender;
- (void)redoLast:(id)sender;
- (BOOL)validateMenuItem:(NSMenuItem *)item;
@end
@interface NTCanvasView (Drawing) <CALayerDelegate>
@end

namespace {

typedef std::string S;
typedef std::map<S, S> State;

FILE *out;
S env(const char *name) { return getenv(name) ? getenv(name) : ""; }
void say(const S &line) {
  fprintf(out, "%s\n", line.c_str());
  fflush(out);
}
S format(const char *f, ...) {
  char b[4096];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  return b;
}
// every bit of it, as driver.mm's under DRIVE_EXACT
S num(double v) {
  unsigned long long bits;
  std::memcpy(&bits, &v, sizeof bits);
  return format("%llx", bits);
}
S text(const std::wstring &w) { return ::to_string(w); }
S md5(const S &b) {
  unsigned char d[CC_MD5_DIGEST_LENGTH];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  CC_MD5(b.data(), (CC_LONG)b.size(), d);
#pragma clang diagnostic pop
  return format("%02x%02x%02x%02x", d[0], d[1], d[2], d[3]);
}
std::vector<S> words(const S &line, char at = ' ') {
  std::vector<S> r;
  std::stringstream s(line);
  for (S w; std::getline(s, w, at);)
    if (!w.empty()) r.push_back(w);
  return r;
}

ShellApplication *app() { return static_cast<ShellApplication *>(TTool::getApplication()); }
ToonzScene *scene() { return app()->getCurrentScene()->getScene(); }

NTCanvasView *canvasIn(NSView *view) {
  if ([view isKindOfClass:objc_getClass("NTCanvasView")]) return (NTCanvasView *)view;
  for (NSView *v in view.subviews)
    if (NTCanvasView *c = canvasIn(v)) return c;
  return nil;
}
NTCanvasView *canvas() {
  for (NSWindow *w in NSApp.windows)
    if (NTCanvasView *c = canvasIn(w.contentView)) return c;
  return nil;
}

//------------------------------------------------------------------------------
// The state, in driver.mm's words

S image(const TImageP &img) {
  if (!img) return "none";
  if (TVectorImageP v = img) {
    S b;
    for (UINT i = 0; i < v->getStrokeCount(); ++i) {
      TStroke *s = v->getStroke(i);
      b += std::to_string(s->getStyle()) + ":";
      for (int k = 0; k < s->getControlPointCount(); ++k) {
        const TThickPoint p = s->getControlPoint(k);
        b += num(p.x) + "," + num(p.y) + "," + num(p.thick) + ";";
      }
    }
    return format("v%d-%s", (int)v->getStrokeCount(), md5(b).c_str());
  }
  TRasterP r;
  S more;
  if (TToonzImageP t = img) {
    r             = t->getRaster();
    const TRect s = t->getSavebox();
    more          = format("[%d,%d,%d,%d]", s.x0, s.y0, s.x1, s.y1);
  } else if (TRasterImageP i = img)
    r = i->getRaster();
  if (!r) return "other";
  S b;
  r->lock();
  for (int y = 0; y < r->getLy(); ++y)
    b.append((const char *)r->getRawData(0, y), r->getLx() * r->getPixelSize());
  r->unlock();
  return format("r%dx%d-%s", r->getLx(), r->getLy(), md5(b).c_str()) + more;
}

S cellName(const TXshCell &c) {
  if (c.isEmpty()) return "-";
  return text(c.m_level->getName()) + "." + c.m_frameId.expand(TFrameId::NO_PAD);
}

State state() {
  State s;
  ToonzScene *sc = scene();
  TXsheet *x     = sc->getTopXsheet();
  s["top"]       = format("columns %d frames %d", x->getColumnCount(), x->getFrameCount());
  for (int c = 0; c < x->getColumnCount(); ++c) {
    TXshColumn *col = x->getColumn(c);
    int r0, r1;
    if (!col || !col->getCellColumn()) continue;
    S l = format("type %d |", (int)col->getColumnType());
    col->getCellColumn()->getRange(r0, r1);
    for (int r = r0; r <= r1; ++r) l += " " + cellName(col->getCellColumn()->getCell(r));
    s[format("top col %02d", c)] = l;
  }
  for (int i = 0; i < sc->getLevelSet()->getLevelCount(); ++i) {
    TXshLevel *l        = sc->getLevelSet()->getLevel(i);
    TXshSimpleLevel *sl = l->getSimpleLevel();
    if (!sl) continue;
    S d = format("type %d path %s dirty %d |", l->getType(),
                 text(l->getPath().getWideString()).c_str(), int(sl->getDirtyFlag()));
    std::vector<TFrameId> fids;
    sl->getFids(fids);
    for (auto &f : fids)
      d += " " + f.expand(TFrameId::NO_PAD) + "=" + image(sl->getFrame(f, false));
    s["level " + text(l->getName())] = d;
  }
  TXshLevel *lv = app()->getCurrentLevel()->getLevel();
  s["current"]  = format(
      "row %d column %d scene level %s object %s sheet top", app()->getCurrentFrame()->getFrame(),
      app()->getCurrentColumn()->getColumnIndex(), lv ? text(lv->getName()).c_str() : "none",
      app()->getCurrentObject()->getObjectId().toString().c_str());
  const TSelection *selection = app()->getCurrentSelection()->getSelection();
  const ShellCells cells      = app()->getCellSelection()->cells();
  S columns                   = "columns";
  for (int c : app()->getColumnSelection()->columns()) columns += " " + std::to_string(c);
  s["selection"]              = !selection ? "none"
                   : selection == app()->getColumnSelection() ? columns
                   : selection != app()->getCellSelection()
                       ? "other"
                       : format("cells %d,%d-%d,%d", cells.r0, cells.c0, cells.r1, cells.c1);
  s["tool"]       = app()->getCurrentTool()->getRequestedToolName();
  s["scene"]      = format("dirty %d", int(app()->getCurrentScene()->getDirtyFlag()));
  TUndoManager *u = TUndoManager::manager();
  const int at    = u->getCurrentHistoryIndex();
  TUndo *item     = at > 0 ? u->getUndoItem(at) : nullptr;
  s["history"]    = format("%d of %d ", at, u->getHistoryCount());
  if (item)
    s["history"] += std::to_string(item->getHistoryType()) + " " + text(item->getHistoryString());
  const OnionSkinMask &mask = app()->getCurrentOnionSkin()->getOnionSkinMask();
  if (mask.isEnabled() || mask.isWholeScene() || !mask.isEmpty()) {
    auto mark = [](int at, double opacity) {
      return " " + std::to_string(at) + (opacity < 0 ? "" : format("(%d)", (int)std::lround(opacity * 100)));
    };
    S l = S(mask.isEnabled() ? "on " : "off ") + (mask.isWholeScene() ? "all" : "one") + ", fixed";
    for (int i = 0; i < mask.getFosCount(); ++i) l += mark(mask.getFos(i), mask.getFosOpacity(mask.getFos(i)));
    l += ", moving";
    for (int i = 0; i < mask.getMosCount(); ++i) l += mark(mask.getMos(i), mask.getMosOpacity(mask.getMos(i)));
    s["onion"] = l;
  }
  int from, to, by;
  sc->getProperties()->getPreviewProperties()->getRange(from, to, by);
  if (from <= to) s["range"] = format("%d %d %d", from, to, by);
  const S file = env("DRIVE_WORK") + "/state.xml";
  {
    TOStream os{TFilePath(file)};
    os.openChild("tnz");
    os.openChild("levelSet");
    sc->getLevelSet()->saveData(os);
    os.closeChild();
    os.openChild("xsheet");
    os << *sc->getTopXsheet();
    os.closeChild();
    os.closeChild();
  }
  std::ifstream f(file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  s["file"] = nexttoonz_test::canonicalScene(ss.str());
  return s;
}

//------------------------------------------------------------------------------
// The events

bool isTiming;  // the frames, below
double now() { return NSProcessInfo.processInfo.systemUptime; }

NSEventModifierFlags modifiers(const S &keys) {
  NSEventModifierFlags m = 0;
  for (char c : keys)
    m |= c == 's'   ? NSEventModifierFlagShift
         : c == 'c' ? NSEventModifierFlagCommand
         : c == 'a' ? NSEventModifierFlagOption
         : c == 'k' ? NSEventModifierFlagNumericPad
                    : 0;
  return m;
}

// points from the middle of the view, y up: driver.mm's place(), in the
// window's coordinates
NSPoint place(double x, double y) {
  const NSSize size = canvas().bounds.size;
  const NSPoint p   = NSMakePoint(((int)size.width - 1) / 2 + x, ((int)size.height - 1) / 2 - y);
  return [canvas() convertPoint:p toView:nil];
}
NSPoint place(const S &xy) {
  const size_t c = xy.find(',');
  return place(std::atoi(xy.c_str()), std::atoi(xy.c_str() + c + 1));
}

// An event cannot be told that it is of the middle button. By way of a CGEvent
// it can, but its place comes back changed, by up to a point on some screens.
NSInteger middleButton(NSEvent *event, SEL) {
  const NSEventType t = event.type;
  return t == NSEventTypeOtherMouseDown || t == NSEventTypeOtherMouseDragged || t == NSEventTypeOtherMouseUp ? 2
         : t == NSEventTypeRightMouseDown || t == NSEventTypeRightMouseDragged || t == NSEventTypeRightMouseUp ? 1
                                                                                                             : 0;
}

void pointer(NSEventType type, NSPoint at, NSEventModifierFlags m, int clicks = 1) {
  // (the Hand tool takes no move that comes within 10 ms of another)
  if (!isTiming && (type == NSEventTypeMouseMoved || type == NSEventTypeLeftMouseDragged ||
                    type == NSEventTypeOtherMouseDragged))
    usleep(12000);
  NSEvent *e      = [NSEvent mouseEventWithType:type
                                       location:at
                                  modifierFlags:m
                                      timestamp:now()
                                   windowNumber:canvas().window.windowNumber
                                        context:nil
                                    eventNumber:0
                                     clickCount:clicks
                                       pressure:1];
  NTCanvasView *v = canvas();
  switch (type) {
  case NSEventTypeLeftMouseDown:
    return [v mouseDown:e];
  case NSEventTypeLeftMouseDragged:
    return [v mouseDragged:e];
  case NSEventTypeLeftMouseUp:
    return [v mouseUp:e];
  case NSEventTypeRightMouseDown:
    return [v rightMouseDown:e];
  case NSEventTypeRightMouseDragged:
    return [v rightMouseDragged:e];
  case NSEventTypeRightMouseUp:
    return [v rightMouseUp:e];
  case NSEventTypeMouseMoved:
    return [v mouseMoved:e];
  // the middle one: its number is what middleButton() says
  case NSEventTypeOtherMouseDown:
    return [v otherMouseDown:e];
  case NSEventTypeOtherMouseDragged:
    return [v otherMouseDragged:e];
  default:
    return [v otherMouseUp:e];
  }
}

// (US layout)
const std::map<S, CGKeyCode> &keyCodes() {
  static const std::map<S, CGKeyCode> codes = {
      {"A", 0},  {"S", 1},  {"D", 2},  {"F", 3},  {"H", 4},  {"G", 5},  {"Z", 6},  {"X", 7},  {"C", 8},
      {"V", 9},  {"B", 11}, {"Q", 12}, {"W", 13}, {"E", 14}, {"R", 15}, {"Y", 16}, {"T", 17}, {"O", 31},
      {"U", 32}, {"I", 34}, {"P", 35}, {"L", 37}, {"J", 38}, {"'", 39}, {"K", 40}, {";", 41}, {"N", 45}, {"/", 44},
      {"M", 46}, {"Return", 36}, {"Space", 49}, {"Backspace", 51}, {"Escape", 53}, {"Esc", 53}, {"Del", 117},
      {"Left", 123}, {"Right", 124}, {"Down", 125}, {"Up", 126}};
  return codes;
}

S key(const S &name, const S &keys) {
  static const std::map<S, unichar> special = {{"Up", NSUpArrowFunctionKey},
                                               {"Down", NSDownArrowFunctionKey},
                                               {"Left", NSLeftArrowFunctionKey},
                                               {"Right", NSRightArrowFunctionKey},
                                               {"Escape", 0x1b},
                                               {"Esc", 0x1b},
                                               {"Return", '\r'},
                                               {"Backspace", 0x7f},
                                               {"Del", NSDeleteFunctionKey},
                                               {"Space", ' '}};
  const auto s                              = special.find(name);
  const unichar c  = s != special.end() ? s->second : (unichar)std::tolower(name[0]);
  NSString *letter = [NSString stringWithCharacters:&c length:1];
  NTCanvasView *v  = canvas();
  S upper          = name;
  if (upper.size() == 1) upper[0] = (char)std::toupper(upper[0]);
  const auto code  = keyCodes().find(upper);
  const auto event = [&](NSEventType type) {
    return [NSEvent keyEventWithType:type
                            location:NSZeroPoint
                       modifierFlags:modifiers(keys)
                           timestamp:now()
                        windowNumber:v.window.windowNumber
                             context:nil
                          characters:letter
         charactersIgnoringModifiers:letter
                           isARepeat:NO
                             keyCode:code != keyCodes().end() ? code->second : 0];
  };
  // as NSApplication: whoever wants it as a shortcut first
  if (![v performKeyEquivalent:event(NSEventTypeKeyDown)]) [v keyDown:event(NSEventTypeKeyDown)];
  [v keyUp:event(NSEventTypeKeyUp)];
  return "";
}

//------------------------------------------------------------------------------
// The pictures

// A key as the system's keyboard sends it, with its number: a menu looks at that
// as well
S hit(const S &name, const S &keys) {
  const auto code = keyCodes().find(name);
  if (code == keyCodes().end()) return "no such key";
  const NSEventModifierFlags m = modifiers(keys);
  if ([canvas().window.firstResponder isKindOfClass:NSText.class]) say("  typed in a field");
  for (bool isDown : {true, false}) {
    CGEventRef e = CGEventCreateKeyboardEvent(nullptr, code->second, isDown);
    CGEventSetFlags(e, (CGEventFlags)m);
    CGEventPost(kCGHIDEventTap, e);
    CFRelease(e);
  }
  return "";
}

// Whether what is let go of there comes to our window: another one may be in
// front, or ours lets everything through (takeFocus()). The second is for
// another thread.
bool isOursNow(CGPoint at) {
  const NSPoint p = NSMakePoint(at.x, NSScreen.screens[0].frame.size.height - at.y);
  return [NSWindow windowNumberAtPoint:p belowWindowWithWindowNumber:0] == canvas().window.windowNumber;
}
bool isOursAt(CGPoint at) {
  auto isOurs               = std::make_shared<std::atomic<bool>>(false);
  dispatch_semaphore_t said = dispatch_semaphore_create(0);
  dispatch_async(dispatch_get_main_queue(), ^{
    *isOurs = isOursNow(at);
    dispatch_semaphore_signal(said);
  });
  dispatch_semaphore_wait(said, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
  return *isOurs;
}

// The Mac's own pointer, held down from the first of the places to the last.
// With \p isPutBack it is let go of there only if that is our window, else
// where it was taken, and that is said.
void handAlong(const std::vector<CGPoint> &way, int pause, std::shared_ptr<std::atomic<bool>> isPutBack = nullptr) {
  std::thread([way, pause, isPutBack] {
    const auto send = [pause](CGEventType type, CGPoint at) {
      CGEventRef e = CGEventCreateMouseEvent(nullptr, type, at, kCGMouseButtonLeft);
      CGEventPost(kCGHIDEventTap, e);
      CFRelease(e);
      usleep(pause);
    };
    send(kCGEventMouseMoved, way[0]);
    send(kCGEventLeftMouseDown, way[0]);
    for (const CGPoint &p : way) send(kCGEventLeftMouseDragged, p);
    if (isPutBack && !isOursAt(way.back())) {
      *isPutBack = true;
      for (auto p = way.rbegin(); p != way.rend(); ++p) send(kCGEventLeftMouseDragged, *p);
      return send(kCGEventLeftMouseUp, way[0]);
    }
    send(kCGEventLeftMouseUp, way.back());
  }).detach();
}

NSWindow *besideWindow();
NSWindow *frontWindow();
void look(const S &name) {
  // The window as it is on screen. A program may look at its own.
  typedef CGImageRef (*Create)(CGRect, uint32_t, uint32_t, uint32_t);
  static Create create = (Create)dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
  CGImageRef i =
      create ? create(CGRectNull, 8, (uint32_t)canvas().window.windowNumber, 1 | 8) : nullptr;
  // with what is open beside it
  if (NSWindow *other = besideWindow()) {
    typedef CGImageRef (*CreateOf)(CGRect, CFArrayRef, uint32_t);
    static CreateOf createOf = (CreateOf)dlsym(RTLD_DEFAULT, "CGWindowListCreateImageFromArray");
    const void *ids[]        = {(void *)(uintptr_t)other.windowNumber, (void *)(uintptr_t)canvas().window.windowNumber};
    const CFArrayRef both    = CFArrayCreate(nullptr, ids, 2, nullptr);
    if (CGImageRef two = createOf ? createOf(CGRectNull, both, 1 | 8) : nullptr) {
      CGImageRelease(i);
      i = two;
    }
    CFRelease(both);
  }
  if (!i) return say("  no picture of the window");
  NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithCGImage:i];
  CGImageRelease(i);
  [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
      writeToFile:@((env("DRIVE_FILES") + "/" + name + ".png").c_str())
       atomically:YES];
}

//------------------------------------------------------------------------------
// How long it takes: hooks around the view's displayLayer: and the layer's
// nextDrawable, which every frame that is shown goes through

struct Frame {
  double event = 0, start = 0, end = 0, presented = 0;
  bool isDrawn = false, isWhole = false;
  bool isNew = false;  // other tiles than in the one before, or elsewhere
};
std::vector<Frame> frames;
std::vector<std::pair<int, TAffine>> lastTiles;
// A frame that was gone to: when, and which of the frames above were the first
// that looked at the scene since, and the first with all of it
struct Turn {
  double at;
  int first = -1, whole = -1;
};
std::vector<Turn> turns;
double lastEvent;
int drawings;  // that got as far as the layer
IMP oldUpdate, oldNext;

void timedUpdate(NTCanvasView *view, SEL what, CALayer *of) {
  if (!isTiming) return ((void (*)(id, SEL, id))oldUpdate)(view, what, of);
  frames.push_back(Frame());
  const size_t i  = frames.size() - 1;
  frames[i].event = lastEvent;
  frames[i].start = now();
  ((void (*)(id, SEL, id))oldUpdate)(view, what, of);
  frames[i].end     = now();
  frames[i].isWhole = !view.viewport->isBusy();
  std::vector<std::pair<int, TAffine>> tiles;
  for (const ShellViewport::Shown &shown : view.viewport->shown())
    tiles.emplace_back(shown.id, shown.aff);
  frames[i].isNew = tiles != lastTiles;
  lastTiles       = tiles;
  if (turns.empty()) return;
  if (turns.back().first < 0) turns.back().first = int(i);
  if (turns.back().whole < 0 && frames[i].isWhole) turns.back().whole = int(i);
}
id<CAMetalDrawable> timedNext(CAMetalLayer *layer, SEL what) {
  id<CAMetalDrawable> d = ((id<CAMetalDrawable> (*)(id, SEL))oldNext)(layer, what);
  ++drawings;
  if (isTiming && !frames.empty()) {
    const size_t i    = frames.size() - 1;
    frames[i].isDrawn = true;
    [d addPresentedHandler:^(id<MTLDrawable> shown) {
      const double t = shown.presentedTime;
      dispatch_async(dispatch_get_main_queue(), ^{
        if (i < frames.size()) frames[i].presented = t;
      });
    }];
  }
  return d;
}
// The threads that draw hand every tile to the graphics card with this
std::atomic<int> slower(0);
IMP oldCommands;
id slowCommands(id queue, SEL what) {
  if (slower > 0 && !NSThread.isMainThread) usleep(1000 * slower);
  return ((id(*)(id, SEL))oldCommands)(queue, what);
}
void hook() {
  const id<MTLCommandQueue> queue = [((CAMetalLayer *)canvas().layer).device newCommandQueue];
  if (queue)
    oldCommands = method_setImplementation(class_getInstanceMethod(object_getClass(queue), @selector(commandBuffer)),
                                           (IMP)slowCommands);
  Class view = objc_getClass("NTCanvasView");
  oldUpdate  = method_setImplementation(class_getInstanceMethod(view, @selector(displayLayer:)),
                                        (IMP)timedUpdate);
  oldNext    = method_setImplementation(
      class_getInstanceMethod([canvas().layer class], @selector(nextDrawable)), (IMP)timedNext);
}
// A drawing gets its regions, and a tool its size, as the canvas is drawn; the
// steps cannot leave that to the screen's pace. So also when the view would
// wait for a picture on its way to be shown.
void drawNow() {
  NTCanvasView *v = canvas();
  [v setValue:@0 forKey:@"_waiting"];
  [v setValue:@NO forKey:@"_isShown"];
  const int before = drawings;
  v.viewport->settle();
  [v displayLayer:v.layer];
  // the rest of it is drawn by other threads
  if (v.viewport->isBusy()) {
    v.viewport->finish();
    [v setValue:@0 forKey:@"_waiting"];
    [v displayLayer:v.layer];
    if (v.viewport->isBusy()) fprintf(stderr, "driver: NOT FINISHED\n");
  }
  if (drawings == before) fprintf(stderr, "driver: NOT DRAWN\n");
}

// What the window server has for the canvas, asked for by another thread again
// and again: how many pictures it was. For when a drawable does not say when it
// was shown; takes time itself, so not with the numbers that count.
struct Watch {
  std::atomic<bool> isOn{false};
  std::thread thread;
  int asked = 0, others = 0;
  double from = 0;
  void start() {
    NTCanvasView *v       = canvas();
    const CGWindowID id   = CGWindowID(v.window.windowNumber);
    const NSRect inWindow = [v convertRect:v.bounds toView:nil];
    const double height = v.window.frame.size.height, ratio = v.window.backingScaleFactor;
    const CGRect part = CGRectMake(ratio * inWindow.origin.x,
                                   ratio * (height - NSMaxY(inWindow)),
                                   ratio * inWindow.size.width, ratio * inWindow.size.height);
    asked = others = 0;
    from           = now();
    isOn           = true;
    thread         = std::thread([this, id, part] {
      S last;
      while (isOn) {
        @autoreleasepool {
          CGImageRef whole = CGWindowListCreateImage(
              CGRectNull, kCGWindowListOptionIncludingWindow, id,
              kCGWindowImageBoundsIgnoreFraming | kCGWindowImageBestResolution);
          if (!whole) continue;
          CGImageRef image = CGImageCreateWithImageInRect(whole, part);
          CGImageRelease(whole);
          if (!image) continue;
          NSData *data = CFBridgingRelease(
              CGDataProviderCopyData(CGImageGetDataProvider(image)));
          CGImageRelease(image);
          unsigned char sum[CC_SHA1_DIGEST_LENGTH];
          CC_SHA1(data.bytes, CC_LONG(data.length), sum);
          const S is(reinterpret_cast<char *>(sum), sizeof sum);
          ++asked;
          if (!last.empty() && is != last) ++others;
          last = is;
        }
      }
    });
  }
  void stop(const S &what) {
    if (!isOn) return;
    isOn = false;
    thread.join();
    fprintf(stderr, "driver: %s: asked the window server %d times in %.1f s, %d times it had "
                    "another picture\n", what.c_str(), asked, now() - from, others);
  }
} watch;
bool isWatched = false;

void report(const S &what, double untilWhole) {
  std::vector<double> wait, work;
  double first = 0, last = 0;
  int whole = 0, unseen = 0;
  for (const Frame &f : frames) {
    if (!f.isDrawn) continue;
    // (one more when nothing has happened for a while: ShellViewport's kIdle)
    if (f.start - lastEvent > 0.2) continue;
    work.push_back(1000 * (f.end - f.start));
    whole += f.isWhole;
    if (f.presented <= 0) {
      ++unseen;
      continue;
    }
    wait.push_back(1000 * (f.presented - f.event));
    if (!first) first = f.presented;
    last = f.presented;
  }
  std::sort(wait.begin(), wait.end());
  std::sort(work.begin(), work.end());
  const auto of = [](const std::vector<double> &v, double part) {
    return v.empty() ? 0. : v[std::min(v.size() - 1, size_t(part * v.size()))];
  };
  const TDimension size = canvas().viewport->size();
  fprintf(stderr,
          "driver: %s, %d x %d: %d frames, %.0f a second; event to screen %.1f ms "
          "(9 of 10 below %.1f, longest %.1f); main thread in displayLayer: "
          "%.1f ms (9 of 10 below %.1f, longest %.1f); %d of them whole, the last %.0f ms "
          "after the last event; tiles %.0f MB, copies %.0f MB\n",
          what.c_str(), size.lx, size.ly, (int)work.size(),
          last > first ? (wait.size() - 1) / (last - first) : 0., of(wait, .5), of(wait, .9),
          of(wait, 1), of(work, .5), of(work, .9), of(work, 1), whole, untilWhole,
          canvas().viewport->tileMemory() / 1e6, canvas().viewport->copyMemory() / 1e6);
  // The system may not say when they were shown (seen with a television on
  // macOS 12, where it had shown them): the numbers above that need it are then
  // of the others only
  const bool isUnknown = unseen > 0.1 * work.size();
  if (unseen)
    fprintf(stderr, "driver: %s: %d of %d frames have no time at which they were on screen%s\n",
            what.c_str(), unseen, (int)work.size(),
            isUnknown ? ": NOTHING IS KNOWN of how many a second, nor of when they were there" : "");
  if (turns.empty() || isUnknown) return;

  // Of frames that were gone to: a picture that is shown again is none
  std::vector<double> shown, between, toFirst, looking, drawing, showing, toScreen, all;
  for (const Frame &f : frames)
    if (f.isNew && f.isDrawn && f.presented > 0 && f.start - lastEvent <= 0.2)
      shown.push_back(f.presented);
  for (size_t i = 1; i < shown.size(); ++i) between.push_back(1000 * (shown[i] - shown[i - 1]));
  for (const Turn &t : turns) {
    if (t.first < 0 || t.whole < 0) continue;
    const Frame &a = frames[t.first], &b = frames[t.whole];
    toFirst.push_back(1000 * (a.start - t.at));
    looking.push_back(1000 * (a.end - a.start));
    drawing.push_back(1000 * (b.start - a.end));
    showing.push_back(1000 * (b.end - b.start));
    if (b.presented <= 0) continue;
    toScreen.push_back(1000 * (b.presented - b.end));
    all.push_back(1000 * (b.presented - t.at));
  }
  for (auto *v : {&between, &toFirst, &looking, &drawing, &showing, &toScreen, &all})
    std::sort(v->begin(), v->end());
  fprintf(stderr,
          "driver: %s: %d frames gone to, %d new pictures, %.1f a second, %.0f ms between two "
          "(9 of 10 below %.0f, longest %.0f); of a frame: %.1f until it is looked at, %.1f "
          "looking, %.1f (9 of 10 below %.1f) until all is there, %.1f showing, %.1f to the "
          "screen, in all %.1f (9 of 10 below %.1f)\n",
          what.c_str(), (int)turns.size(), (int)shown.size(),
          shown.size() > 1 ? (shown.size() - 1) / (shown.back() - shown.front()) : 0.,
          of(between, .5), of(between, .9), of(between, 1), of(toFirst, .5), of(looking, .5),
          of(drawing, .5), of(drawing, .9), of(showing, .5), of(toScreen, .5), of(all, .5),
          of(all, .9));
}

//------------------------------------------------------------------------------

// The system's panels: written down, and answered with the button of the last
// `reply` step, else that of the first `answer` that is about it, or the first
// one
S reply;
std::vector<std::pair<S, S>> answers;  // what it says, and the button
NSModalResponse answer(NSAlert *alert, SEL) {
  S buttons;
  int chosen = 0;
  S question = S(alert.messageText.UTF8String) + " | " + alert.informativeText.UTF8String;
  std::replace(question.begin(), question.end(), '\n', ' ');
  question = std::regex_replace(
      question, std::regex("[A-Z][a-z]+ \\d+, \\d{4}(,| at) \\d+:\\d+[^.]{0,5}M"), "<time>");
  for (int i = 0; i < (int)alert.buttons.count; ++i) buttons += S("[") + alert.buttons[i].title.UTF8String + "]";
  for (const auto &rule : answers)  // (some are for the Qt application's buttons)
    if (reply.empty() && question.find(rule.first) != S::npos && buttons.find("[" + rule.second + "]") != S::npos) reply = rule.second;
  for (int i = 0; i < (int)alert.buttons.count; ++i)
    if (alert.buttons[i].title.UTF8String == reply) chosen = i;
  // the one an alert gets when it has none: macOS 12 adds it only as it comes up
  if (buttons.empty()) buttons = "[OK]";
  say("  ASKED " + question + " " + buttons);
  reply.clear();
  return NSAlertFirstButtonReturn + chosen;
}

// The file panels: the file of the last `file` step, or Cancel
S file;
NSModalResponse answerPanel(NSSavePanel *panel, SEL) {
  say(S("  ASKED for a file ") + ([panel isKindOfClass:NSOpenPanel.class] ? "to open" : "to save"));
  return file.empty() ? NSModalResponseCancel : NSModalResponseOK;
}
NSURL *answerURL(id, SEL) {
  const S f = file;
  file.clear();
  return [NSURL fileURLWithPath:@(f.c_str())];
}

NSArray<NSURL *> *filesOf(const S &names) {  // of the work folder
  NSMutableArray<NSURL *> *urls = [NSMutableArray array];
  std::istringstream in(names);
  for (S name; in >> name;)
    [urls addObject:[NSURL fileURLWithPath:@((env("DRIVE_WORK") + "/" + name).c_str())]];
  return urls;
}
NSArray<NSURL *> *answerURLs(id, SEL) {
  const S f = file.substr(env("DRIVE_WORK").size() + 1);
  file.clear();
  return filesOf(f);
}

NSMenuItem *itemOf(NSMenu *menu, NSString *title) {
  for (NSMenuItem *i in menu.itemArray) {
    if ([i.title isEqualToString:title]) return i;
    if (NSMenuItem *found = i.submenu ? itemOf(i.submenu, title) : nil) return found;
  }
  return nil;
}
// As if it had been chosen from the menu bar
S menu(const S &title, NSMenu *of = nil) {
  NSMenuItem *item = itemOf(of ? of : NSApp.mainMenu, @(title.c_str()));
  if (!item) return "no such item";
  // (a program behind others has no key window for the window's own items)
  id target = [NSApp targetForAction:item.action to:item.target from:item];
  if (!target && [canvas().window respondsToSelector:item.action]) target = canvas().window;
  if (!target) return "nothing takes it";
  if ([target respondsToSelector:@selector(validateMenuItem:)] && ![target validateMenuItem:item])
    return "disabled";
  [NSApp sendAction:item.action to:target from:item];
  return "";
}

//------------------------------------------------------------------------------
// The panels

// (what is hidden may be there twice: the options of another tool)
NSControl *controlOf(NSView *view, NSString *name) {
  for (NSView *v in view.subviews) {
    if (v.isHidden) continue;
    if ([v isKindOfClass:NSControl.class] &&
        [v.accessibilityLabel isEqualToString:name] &&
        // (what is only read, unless it is of a list)
        !([v isKindOfClass:NSTextField.class] && !((NSTextField *)v).isEditable &&
          ![v.superview isKindOfClass:NSTableCellView.class]))
      return (NSControl *)v;
    if (NSControl *c = controlOf(v, name)) return c;
  }
  return nil;
}

NSTextField *fieldOf(NSView *view, NSString *name) {
  for (NSView *v in view.subviews) {
    if (v.isHidden) continue;
    if ([v isKindOfClass:NSTextField.class] && ((NSTextField *)v).isEditable &&
        [v.accessibilityLabel isEqualToString:name])
      return (NSTextField *)v;
    if (NSTextField *f = fieldOf(v, name)) return f;
  }
  return nil;
}

// (a number has a slider and a field of the same name)
S said(NSControl *c) {
  if (!c) return "no such control";
  if ([c isKindOfClass:NSSlider.class])
    if (NSTextField *f = fieldOf(c.window.contentView, c.accessibilityLabel))
      return S(f.stringValue.UTF8String);
  if ([c isKindOfClass:NSPopUpButton.class]) {
    NSString *title = ((NSPopUpButton *)c).titleOfSelectedItem;
    return title ? S(title.UTF8String) : "nothing chosen";
  }
  if ([c isKindOfClass:NSButton.class])
    return ((NSButton *)c).state == NSControlStateValueOn ? "on" : "off";
  return S(c.stringValue.UTF8String);
}

// What a label says that has a name
NSTextField *noteOf(NSView *view, NSString *name) {
  for (NSView *v in view.subviews) {
    if (v.isHidden) continue;
    if ([v isKindOfClass:NSTextField.class] && !((NSTextField *)v).isEditable &&
        [v.accessibilityLabel isEqualToString:name])
      return (NSTextField *)v;
    if (NSTextField *f = noteOf(v, name)) return f;
  }
  return nil;
}

ShellPalette *palette(NSView *view = nil) {
  for (NSView *v in (view ? view : canvas().window.contentView).subviews)
    if ([v isKindOfClass:NTPalettePanel.class]) return ((NTPalettePanel *)v).palette;
  return nullptr;
}

IMP activate = nullptr;  // the system's (stayBehind)

void takeFocus() {
  NSWindow *window          = canvas().window;
  window.ignoresMouseEvents = NO;
  if (activate)
    ((void (*)(id, SEL, BOOL))activate)(NSApp, @selector(activateIgnoringOtherApps:), YES);
  [window makeKeyAndOrderFront:nil];
}

// A slider asks the system whether the button is still down, and it is not: of
// a drag made of events it would take the first place only
std::atomic<bool> isButtonDown{false};
void holdTheButton() {
  static bool isDone = false;
  if (isDone) return;
  isDone        = true;
  Method method = class_getClassMethod(NSEvent.class, @selector(pressedMouseButtons));
  auto system   = (NSUInteger(*)(id, SEL))method_getImplementation(method);
  method_setImplementation(method, imp_implementationWithBlock(^NSUInteger(id me) {
                             return system(me, @selector(pressedMouseButtons)) | isButtonDown;
                           }));
}

NSEvent *pointerEvent(NSEventType type, NSView *view, NSPoint at, int clicks = 1) {
  return [NSEvent mouseEventWithType:type
                            location:[view convertPoint:at toView:nil]
                       modifierFlags:0
                           timestamp:now()
                        windowNumber:view.window.windowNumber
                             context:nil
                         eventNumber:0
                          clickCount:clicks
                            pressure:type == NSEventTypeLeftMouseUp ? 0 : 1];
}
void post(NSEventType type, NSView *view, NSPoint at, int clicks = 1) {
  [NSApp postEvent:pointerEvent(type, view, at, clicks) atStart:NO];
}

void postKey(NSWindow *window, unichar c) {
  NSString *letter = [NSString stringWithCharacters:&c length:1];
  for (NSEventType type : {NSEventTypeKeyDown, NSEventTypeKeyUp})
    [NSApp postEvent:[NSEvent keyEventWithType:type
                                            location:NSZeroPoint
                                       modifierFlags:0
                                           timestamp:now()
                                        windowNumber:window.windowNumber
                                             context:nil
                                          characters:letter
                         charactersIgnoringModifiers:letter
                                           isARepeat:NO
                                             keyCode:0]
             atStart:NO];
}

S use(NSControl *c, const S &how, const S &what) {
  const NSRect b       = c.bounds;
  const NSPoint middle = NSMakePoint(NSMidX(b), NSMidY(b));
  if (how == "twice") {
    for (int clicks : {1, 2}) {
      post(NSEventTypeLeftMouseDown, c, middle, clicks);
      post(NSEventTypeLeftMouseUp, c, middle, clicks);
    }
  } else if (how == "click") {
    post(NSEventTypeLeftMouseDown, c, middle);
    post(NSEventTypeLeftMouseUp, c, middle);
  } else if (how == "choose") {  // (its menu would have a loop of its own)
    if (![c isKindOfClass:NSPopUpButton.class]) return "no list";
    [(NSPopUpButton *)c selectItemAtIndex:std::atoi(what.c_str())];
    [c sendAction:c.action to:c.target];
  } else if (how == "drag") {
    double part[4] = {0, 0, 0, 0};
    std::sscanf(what.c_str(), "%lf,%lf,%lf,%lf", part, part + 1, part + 2, part + 3);
    const auto at = [&](double t) {
      return NSMakePoint(
          b.origin.x + b.size.width * (part[0] + t * (part[2] - part[0])),
          b.origin.y + b.size.height * (part[1] + t * (part[3] - part[1])));
    };
    post(NSEventTypeLeftMouseDown, c, at(0));
    for (int i = 1; i <= 8; ++i) post(NSEventTypeLeftMouseDragged, c, at(i / 8.));
    post(NSEventTypeLeftMouseUp, c, at(1));
  } else if (how == "hand") {
    // The system's own events, that move the pointer of the Mac: only where
    // nobody works (tools/brix sets this)
    if (env("NT_TURN").empty()) return "not on this Mac";
    double part[4] = {0, 0, 0, 0};
    std::sscanf(what.c_str(), "%lf,%lf,%lf,%lf", part, part + 1, part + 2, part + 3);
    if ([c isKindOfClass:NSSlider.class] && std::count(what.begin(), what.end(), ',') == 1) {
      // <from>,<to> as for slide: where the middle of the knob is
      const double knob = ((NSSlider *)c).knobThickness / b.size.width;
      part[2] = 0.5 * knob + part[1] * (1 - knob), part[0] = 0.5 * knob + part[0] * (1 - knob);
      part[1] = part[3] = 0.5;
    }
    const CGFloat high = NSScreen.screens[0].frame.size.height;
    std::vector<CGPoint> way;
    for (int i = 0; i <= 8; ++i) {
      const double t  = i / 8.;
      const NSPoint p = [c.window
          convertPointToScreen:[c convertPoint:NSMakePoint(b.origin.x + b.size.width * (part[0] + t * (part[2] - part[0])),
                                                           b.origin.y + b.size.height * (part[1] + t * (part[3] - part[1])))
                                        toView:nil]];
      way.push_back(CGPointMake(p.x, high - p.y));
    }
    handAlong(way, 30000);
  } else if (how == "slide") {
    if (![c isKindOfClass:NSSlider.class]) return "no slider";
    const double from = std::atof(what.c_str()), to = std::atof(what.c_str() + what.find(',') + 1);
    const CGFloat knob = ((NSSlider *)c).knobThickness;
    const auto at      = [=](double place) {  // (the timer keeps it)
      return NSMakePoint(b.origin.x + 0.5 * knob + place * (b.size.width - knob), middle.y);
    };
    holdTheButton();
    isButtonDown = true;
    // (and one after the other, as they come from a hand: of those that are
    // there at once it takes the first. And a quarter of a second after the
    // press it goes back to where that was, until the next move: the way has to
    // be longer. With the system's own events, "hand", it does not)
    post(NSEventTypeLeftMouseDown, c, at(from));
    __block int i  = 0;
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.04 repeats:YES block:^(NSTimer *t) {
      ++i;
      if (i > 9) isButtonDown = false, [t invalidate];
      post(i > 9 ? NSEventTypeLeftMouseUp : NSEventTypeLeftMouseDragged, c, at(from + std::min(i, 8) / 8. * (to - from)));
    }];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
  } else {
    NSTextField *f = [c isKindOfClass:NSTextField.class]
                         ? (NSTextField *)c
                         : fieldOf(c.window.contentView, c.accessibilityLabel);
    if (!f) return "no field";
    [f scrollRectToVisible:f.bounds];
    // (which selects all of it, as a second click on a name has done)
    if (!f.currentEditor) [f.window makeFirstResponder:f];
    const bool isLeft = what.size() > 1 && what.compare(what.size() - 2, 2, "^[") == 0;
    NSString *typed   = @(what.substr(0, what.size() - 2 * isLeft).c_str());
    if (!typed.length) postKey(f.window, NSDeleteCharacter);
    for (NSUInteger i = 0; i < typed.length; ++i) postKey(f.window, [typed characterAtIndex:i]);
    postKey(f.window, isLeft ? 0x1b : '\r');
  }
  return "";
}

//------------------------------------------------------------------------------
// The timeline. What its view does not do yet is done with one of the driver's
// own.

ShellTimeline &timeline() {
  static ShellTimeline *line = new ShellTimeline(*app(), nullptr);
  return *line;
}
NTTimelinePanel *timelinePanel(NSView *view = nil);
ShellLayers &layers() { return *timelinePanel().layers; }
ShellOnionSkin &onionSkin() {
  static ShellOnionSkin *onion = new ShellOnionSkin(*app(), nullptr);
  return *onion;
}
ShellPlayback &playback() {
  static ShellPlayback *playback = new ShellPlayback(*app(), nullptr);
  return *playback;
}
// The items of the Qt application's context menu, and whether it has them now
S onRuler(int row, const S &item) {
  ShellOnionSkin &o = onionSkin();
  typedef ShellOnionSkin::Which Which;
  bool hasFixed = false, hasMoving = false;
  for (const ShellOnionMark &m : o.marks()) (m.isFixed ? hasFixed : hasMoving) = true;
  const bool hasBoth = o.isOn() && hasFixed && hasMoving;
  if (item == "Set Start Marker")
    playback().setFrom(row);
  else if (item == "Set Stop Marker")
    playback().setTo(row);
  else if (item == "Remove Markers")
    playback().clearRange();
  else if (item == "Activate Onion Skin" && !o.isOn())
    o.setOn(true);
  else if (item == "Deactivate Onion Skin" && o.isOn())
    o.setOn(false);
  else if (item == "Extend Onion Skin To Scene" && o.isOn() && !o.isWholeScene())
    o.setWholeScene(true);
  else if (item == "Limit Onion Skin To Level" && o.isOn() && o.isWholeScene())
    o.setWholeScene(false);
  else if (item == "Clear All Onion Skin Markers" && o.isOn())
    o.clear(Which::All);
  else if (item == "Clear All Fixed Onion Skin Markers" && hasBoth)
    o.clear(Which::Fixed);
  else if (item == "Clear All Relative Onion Skin Markers" && hasBoth)
    o.clear(Which::Moving);
  else
    return "not there";
  return "";
}
S played(ShellPlayback::How how, size_t count) {
  TFrameHandleCore *f = app()->getCurrentFrame();
  std::vector<int> rows(1, f->getFrame());
  const int listener = f->addListener([&](TFrameHandleCore::Event e) {
    if (e == TFrameHandleCore::Event::FrameSwitched && f->getFrame() != rows.back() &&
        !(count && rows.size() >= count))
      rows.push_back(f->getFrame());
  });
  playback().play(how, 0);
  int ticks = 0;  // (one frame, round and round, never gets to the count)
  while (playback().isPlaying() && !(count && rows.size() >= count) && ++ticks < 1000)
    playback().tick(playback().due());
  const bool isStuck = ticks == 1000;
  playback().stop();
  f->removeListener(listener);
  S said;
  for (int row : rows) said += " " + std::to_string(row);
  say("  played" + said + (isStuck ? " and on" : ""));
  return "";
}
NTTimelinePanel *timelinePanel(NSView *view) {
  for (NSView *v in (view ? view : canvas().window.contentView).subviews)
    if ([v isKindOfClass:NTTimelinePanel.class]) return (NTTimelinePanel *)v;
  return nil;
}
// Events for the program, as they come from the system: down, on, up
void dragOn(NSView *view, const std::vector<NSPoint> &way, NSEventModifierFlags m, bool isHeld = false, int clicks = 1) {
  const auto send = [&](NSEventType type, NSPoint at) {
    [NSApp postEvent:[NSEvent mouseEventWithType:type
                                        location:[view convertPoint:at toView:nil]
                                   modifierFlags:m
                                       timestamp:now()
                                    windowNumber:view.window.windowNumber
                                         context:nil
                                     eventNumber:0
                                      clickCount:clicks
                                        pressure:type == NSEventTypeLeftMouseUp ? 0 : 1]
             atStart:NO];
  };
  static NSPoint last;
  if (way.empty()) return send(NSEventTypeLeftMouseUp, last);
  last = way.back();
  send(NSEventTypeLeftMouseDown, way[0]);
  for (size_t i = 1; i < way.size(); ++i) send(NSEventTypeLeftMouseDragged, way[i]);
  if (!isHeld) send(NSEventTypeLeftMouseUp, way.back());
}
NSWindow *besideWindow() {
  NSWindow *form = canvas().window.attachedSheet;
  return form ? form : timelinePanel().opacity.contentViewController.view.window;
}
// what is worked with: the form over the window, if there is one
NSWindow *frontWindow() {
  NSWindow *form = canvas().window.attachedSheet;
  return form ? form : canvas().window;
}
// How much is seen of a mark, where that is shown
S saidOpacity() {
  NSView *in = timelinePanel().opacity.contentViewController.view;
  if (!in) return "not shown";
  return "opacity " + S(fieldOf(in, @"Opacity Value").stringValue.UTF8String) + ", auto " + said(controlOf(in, @"Auto"));
}
// In the ruler, at a frame: in the line of the marks of that kind, or at the numbers
NSPoint atRuler(const S &where, int row) {
  NTTimelinePanel *panel          = timelinePanel();
  const ShellTimelineLayout place = panel.places;
  const double y = where == "fixed" ? 0.25 * place.markHeight : where == "moving" ? 0.75 * place.markHeight : place.markHeight + (where == "range" ? 3 : 10);
  return NSMakePoint(place.x(row) + 0.5 * place.frameWidth - NSMinX(panel.seen), y);
}
NSEvent *eventOnRuler(NSEventType type, const S &where, int row) {
  NTTimelinePanel *panel = timelinePanel();
  return [NSEvent mouseEventWithType:type
                            location:[panel.ruler convertPoint:atRuler(where, row) toView:nil]
                       modifierFlags:0
                           timestamp:now()
                        windowNumber:panel.window.windowNumber
                             context:nil
                         eventNumber:0
                          clickCount:type == NSEventTypeMouseMoved ? 0 : 1
                            pressure:type == NSEventTypeMouseMoved ? 0 : 1];
}
// isHeld: the button stays down
S onLine(const std::vector<S> &a, bool isHeld = false) {
  NTTimelinePanel *panel          = timelinePanel();
  const ShellTimelineLayout place = panel.places;
  const bool isMark = a[0] == "mark_drag", isRuler = isMark || a[0] == "ruler_drag", isTab = a[0] == "tab_drag", isGrip = a[0] == "grip_drag";
  NSControl *on = isRuler ? panel.ruler : panel.cells;
  std::vector<NSPoint> way;
  if (isTab) {
    const ShellCells s = panel.timeline->selection();
    if (s.isEmpty()) return "nothing is selected";
    const auto tab = a[1] == "start" ? place.start(s) : place.end(s);
    way.push_back(NSMakePoint(tab.x + 0.5 * tab.width, tab.y + 0.5 * tab.height));
  }
  for (size_t i = isRuler && !isMark ? 1 : 2; i < a.size(); ++i) {
    const int row = std::atoi(a[i].c_str());
    const int column = isRuler || isTab ? 0 : std::atoi(a[i].c_str() + a[i].find(',') + 1);
    const double x = place.x(row) + 0.5 * place.frameWidth;
    way.push_back(isRuler ? atRuler(isMark ? a[1] : "numbers", row)
                  : isTab ? NSMakePoint(x, way[0].y)
                          : NSMakePoint(x, place.y(column) + (isGrip ? 2 : 0.5 * place.layerHeight)));
  }
  if (!NSPointInRect(isRuler ? NSMakePoint(way[0].x + NSMinX(panel.seen), NSMidY(panel.seen)) : way[0], panel.seen))
    return "not seen there";
  dragOn(on, way, isRuler ? 0 : isTab ? (a[1] == "start" ? NSEventModifierFlagCommand : 0) : modifiers(a[1]), isHeld);
  return "";
}
}  // namespace
// Two fingers, or the wheel, over a frame of the timeline
@interface NTDrivenEvent : NSEvent
@property(nonatomic) NSPoint at;
@property(nonatomic) CGFloat by;
@end
@implementation NTDrivenEvent
- (NSPoint)locationInWindow {
  return _at;
}
- (CGFloat)magnification {
  return _by;
}
- (CGFloat)scrollingDeltaY {
  return _by;
}
- (BOOL)hasPreciseScrollingDeltas {
  return NO;
}
- (NSEventModifierFlags)modifierFlags {
  return NSEventModifierFlagCommand;
}
@end
// Files that come over the window
@interface NTDrivenDrag : NSObject <NSDraggingInfo>
@property(nonatomic) NSPoint draggingLocation;
@property(nonatomic) NSPasteboard *draggingPasteboard;
@property NSDraggingFormation draggingFormation;
@property BOOL animatesToDestination;
@property NSInteger numberOfValidItemsForDrop;
@end
@implementation NTDrivenDrag
- (NSWindow *)draggingDestinationWindow {
  return canvas().window;
}
- (NSDragOperation)draggingSourceOperationMask {
  return NSDragOperationCopy | NSDragOperationGeneric;
}
- (NSPoint)draggedImageLocation {
  return _draggingLocation;
}
- (NSImage *)draggedImage {
  return nil;
}
- (id)draggingSource {
  return nil;
}
- (NSInteger)draggingSequenceNumber {
  return 1;
}
- (void)slideDraggedImageTo:(NSPoint)point {
}
- (NSArray<NSString *> *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)url {
  return nil;
}
- (NSSpringLoadingHighlight)springLoadingHighlight {
  return NSSpringLoadingHighlightNone;
}
- (void)resetSpringLoading {
}
- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)options
                                  forView:(NSView *)view
                                  classes:(NSArray<Class> *)classes
                            searchOptions:(NSDictionary<NSPasteboardReadingOptionKey, id> *)search
                               usingBlock:(void (^)(NSDraggingItem *, NSInteger, BOOL *))block {
}
@end
// Something beside the window that files can be dragged from
@interface NTDrivenFiles : NSView <NSDraggingSource>
@property(nonatomic) NSArray<NSURL *> *files;
@end
@implementation NTDrivenFiles
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  return YES;
}
- (void)mouseDown:(NSEvent *)event {
  NSMutableArray<NSDraggingItem *> *items = [NSMutableArray array];
  for (NSURL *file in _files) {
    NSDraggingItem *item = [[NSDraggingItem alloc] initWithPasteboardWriter:file];
    [item setDraggingFrame:NSMakeRect(4, 4, 32, 32) contents:[NSWorkspace.sharedWorkspace iconForFile:file.path]];
    [items addObject:item];
  }
  [self beginDraggingSessionWithItems:items event:event source:self];
}
- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
  // (let go of beside the window they would be copied to the desktop)
  return context == NSDraggingContextWithinApplication ? NSDragOperationCopy : NSDragOperationNone;
}
- (void)draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)point operation:(NSDragOperation)operation {
  say(operation == NSDragOperationCopy ? "  it took them" : "  it did not take them");
  [self.window orderOut:nil];
}
@end
namespace {
// Null: it is not seen
NSView *viewAt(const S &where, NSPoint &at) {
  NTTimelinePanel *panel = timelinePanel();
  NSView *on             = canvas();
  at                     = NSMakePoint(NSMidX(on.bounds), NSMidY(on.bounds));
  int row = 0, column = 0;
  if (std::sscanf(where.c_str(), "%d,%d", &row, &column) == 2) {
    on                               = panel.cells;
    const ShellTimelineLayout places = panel.places;
    at = NSMakePoint(places.x(row) + places.frameWidth / 2, places.y(column) + places.layerHeight / 2);
    if (!NSPointInRect(at, panel.seen)) return nil;
  }
  return on;
}
S carryFiles(const S &where, const S &names, std::shared_ptr<std::atomic<bool>> isPutBack) {
  NSPoint at;
  NSView *on = viewAt(where, at);
  if (!on) return "not seen there";
  static NSWindow *window;
  const NSRect ours = canvas().window.frame;
  window            = [[NSWindow alloc] initWithContentRect:NSMakeRect(NSMaxX(ours) - 60, NSMaxY(ours) - 140, 40, 40)
                                        styleMask:NSWindowStyleMaskBorderless
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
  window.releasedWhenClosed = NO;
  window.level              = NSFloatingWindowLevel;
  NTDrivenFiles *files      = [[NTDrivenFiles alloc] initWithFrame:NSMakeRect(0, 0, 40, 40)];
  files.files               = filesOf(names);
  window.contentView        = files;
  [window orderFront:nil];
  const CGFloat high = NSScreen.screens[0].frame.size.height;
  const NSPoint to = [on.window convertPointToScreen:[on convertPoint:at toView:nil]], from = NSMakePoint(NSMidX(window.frame), NSMidY(window.frame));
  std::vector<CGPoint> way;
  for (int i = 0; i <= 24; ++i) {
    const double t = std::min(1., i / 16.);
    way.push_back(CGPointMake(from.x + t * (to.x - from.x), high - (from.y + t * (to.y - from.y))));
  }
  if (!isOursNow(way.back())) {
    [window orderOut:nil];
    return "another window is there: not dragged";
  }
  handAlong(way, 40000, isPutBack);
  return "";
}
S dropFiles(const S &where, const S &names, bool isDropped) {
  NTTimelinePanel *panel = timelinePanel();
  NSPoint at;
  NSView *on = viewAt(where, at);
  if (!on) return "not seen there";
  static NTDrivenDrag *drag;
  if (!drag) drag = [[NTDrivenDrag alloc] init];
  drag.draggingPasteboard = [NSPasteboard pasteboardWithUniqueName];
  [drag.draggingPasteboard writeObjects:filesOf(names)];
  drag.draggingLocation = [on convertPoint:at toView:nil];
  if (![on.registeredDraggedTypes containsObject:NSPasteboardTypeFileURL]) return "takes no files";
  NSDragOperation what = [on draggingEntered:drag];
  // (what a view does not have itself asks a drag of the system's)
  const bool isOnCells = on != canvas();
  if (isOnCells) what = [on draggingUpdated:drag];
  if (what == NSDragOperationNone) {
    if (isOnCells) [on draggingExited:drag];
    return "not taken";
  }
  if (!isDropped) return "";
  const BOOL isDone = [on performDragOperation:drag];
  if (isOnCells) [on draggingEnded:drag];
  return isDone ? "" : "not done";
}
}  // namespace
namespace {
void sayMenu(NSMenu *menu);
// What a click with the right button offers there, and what of it is grey
S menuOnLine(const S &rc) {
  NTTimelinePanel *panel          = timelinePanel();
  const ShellTimelineLayout place = panel.places;
  const auto cell                 = std::pair<int, int>(std::atoi(rc.c_str()), std::atoi(rc.c_str() + rc.find(',') + 1));
  const NSPoint at = NSMakePoint(place.x(cell.first) + 0.5 * place.frameWidth, place.y(cell.second) + 0.5 * place.layerHeight);
  NSMenu *menu = [panel.cells menuForEvent:[NSEvent mouseEventWithType:NSEventTypeRightMouseDown
                                                              location:[panel.cells convertPoint:at toView:nil]
                                                         modifierFlags:0
                                                             timestamp:now()
                                                          windowNumber:panel.window.windowNumber
                                                               context:nil
                                                           eventNumber:0
                                                            clickCount:1
                                                              pressure:1]];
  if (!menu) return "none";
  sayMenu(menu);
  return "";
}
// On the name, or beside it if it is not seen
NSPoint onLayer(NSView *header) { return NSMakePoint(NSMaxX(header.bounds) - 30, NSMidY(header.bounds)); }
S onLayers(const std::vector<S> &a, int clicks) {
  NTTimelinePanel *panel = timelinePanel();
  const bool isDrag      = a[0] == "layer_drag";
  const auto at          = [&](size_t i) { return std::atoi(a[i].c_str()); };
  NSView *first          = [panel headerOf:at(isDrag ? 2 : 1)];
  if (!first) return "not seen there";
  std::vector<NSPoint> way = {onLayer(first)};
  for (size_t i = 3; isDrag && i < a.size(); ++i)
    way.push_back(NSMakePoint(way[0].x, way[0].y + (at(2) - at(i)) * panel.places.layerHeight));
  dragOn(first, way, isDrag ? modifiers(a[1]) : 0, false, clicks);
  return "";
}
S menuOnLayer(int column) {
  NSView *header = [timelinePanel() headerOf:column];
  if (!header) return "not seen there";
  NSMenu *menu = [header menuForEvent:NSApp.currentEvent];
  if (!menu) return "none";
  sayMenu(menu);
  return "";
}
void sayMenu(NSMenu *menu) {
  S said;
  const std::function<void(NSMenu *)> list = [&](NSMenu *of) {
    for (NSMenuItem *item in of.itemArray) {
      if (item.isSeparatorItem) continue;
      if (item.submenu) {
        list(item.submenu);
        continue;
      }
      said += (said.empty() ? "" : ", ") + S(item.title.UTF8String);
      if (![(NTAppDelegate *)NSApp.delegate validateMenuItem:item]) said += " (grey)";
      if (item.state == NSControlStateValueOn) said += " (ticked)";
    }
  };
  list(menu);
  say("  offers " + said);
}
// What the headers say, as somebody reads them
void sayLine() {
  NTTimelinePanel *panel          = timelinePanel();
  const ShellTimelineLayout place = panel.places;
  [panel layoutSubtreeIfNeeded];
  say(format("  line: room for %d frames, %d layers; seen from frame %g and %g layers below the top",
             place.frames, place.layers, NSMinX(panel.seen) / place.frameWidth,
             NSMinY(panel.seen) / place.layerHeight));
  for (NSView *v in panel.subviews)
    for (NSView *row in v.subviews) {
      if (row.isHidden || ![row isKindOfClass:objc_getClass("NTLayerHeader")]) continue;
      const auto sign = [&](NSString *key) {
        NSButton *b = [row valueForKey:key];
        return S(key.UTF8String) + (b.isHidden ? " none" : b.state == NSControlStateValueOn ? " on" : " off");
      };
      say(format("  line %g: column %d%s, %s, %s, ", row.frame.origin.y,
                 [[row valueForKey:@"column"] intValue] + 1,
                 [[row valueForKey:@"isCurrent"] boolValue] ? " (current)" : "", sign(@"eye").c_str(),
                 sign(@"lock").c_str()) +
          S(((NSTextField *)[row valueForKey:@"name"]).stringValue.UTF8String));
    }
}
// How often and how long a method of one argument, or none, was at work, itself
// and what it calls
struct Spent {
  const char *what;
  int times = 0;
  double ms = 0, first = -1;
  Spent(const char *name, const char *of, const char *method) : what(name) {
    Method m = class_getInstanceMethod(objc_getClass(of), sel_registerName(method));
    if (!m) return;
    static std::map<Method, Spent **> all;
    if (!all.count(m)) {
      Spent **to = all[m] = new Spent *(nullptr);
      const SEL name = sel_registerName(method);
      const IMP old  = method_getImplementation(m);
      method_setImplementation(m, imp_implementationWithBlock(^(id me, __unsafe_unretained id with) {  // (or whatever is there)
        const double start = now();
        ((void (*)(id, SEL, __unsafe_unretained id))old)(me, name, with);
        if (!*to) return;
        const double ms = 1000 * (now() - start);
        if ((*to)->first < 0) (*to)->first = ms;
        (*to)->times += 1, (*to)->ms += ms;
      }));
    }
    m_to  = all[m];
    *m_to = this;
  }
  ~Spent() {
    if (m_to) *m_to = nullptr;
  }
  Spent(const Spent &) = delete;

private:
  Spent **m_to = nullptr;
};
void timeLine(int layers, int count) {
  TXsheet *x       = app()->getCurrentXsheet()->getXsheet();
  TXshLevel *level = nullptr;
  for (int i = 0; !level && i < scene()->getLevelSet()->getLevelCount(); ++i)
    if (scene()->getLevelSet()->getLevel(i)->getSimpleLevel()) level = scene()->getLevelSet()->getLevel(i);
  std::vector<TFrameId> fids;
  if (level) level->getSimpleLevel()->getFids(fids);
  if (fids.empty()) return say("  no level");
  const int first = x->getColumnCount();
  for (int c = first; c < layers - 1; ++c)
    for (int r = 0; r < count; ++r) x->setCell(r, c, TXshCell(level, fids[(r / (1 + c % 3)) % fids.size()]));
  x->updateFrameCount();
  app()->getCurrentXsheet()->notifyXsheetChanged();
  NTTimelinePanel *panel = timelinePanel();
  // (the canvas has nothing of its own to do in these)
  const auto took = [&](const char *what, int times, const std::function<void(int)> &one) {
    std::vector<double> ms, before;  // and before it is drawn
    Spent made("options made", "NTOptionsBar", "make"), shown("options shown", "NTOptionsBar", "showValues"),
        styles("palette made", "NTPalettePanel", "show"), values("palette shown", "NTPalettePanel", "showValues"),
        cells("all of the timeline", "NTTimelinePanel", "showAll"), scrolled("the timeline scrolled", "NTTimelinePanel", "scrolled:");
    for (int i = 0; i < times; ++i) {
      const double start = now();
      one(i);
      before.push_back(1000 * (now() - start));
      [panel layoutSubtreeIfNeeded];
      [panel displayIfNeeded];
      [CATransaction flush];
      ms.push_back(1000 * (now() - start));
    }
    const double first = ms[0], firstSaid = before[0];
    std::sort(ms.begin(), ms.end());
    std::sort(before.begin(), before.end());
    fprintf(stderr, "driver: the timeline, %d layers and %d frames: %s %.2f ms (9 of 10 below %.2f, longest %.2f), %.2f of it to say so; the first %.2f, %.2f to say so\n",
            x->getColumnCount(), x->getFrameCount(), what, ms[ms.size() / 2], ms[ms.size() * 9 / 10], ms.back(), before[before.size() / 2],
            first, firstSaid);
    for (const Spent *part : {&made, &shown, &styles, &values, &cells, &scrolled})
      if (part->times)
        fprintf(stderr, "driver:   %s %.1f times, %.2f ms each time, the first %.2f\n", part->what, double(part->times) / times,
                part->ms / part->times, part->first);
  };
  [panel changed:ShellTimeline::Change::Cells];
  app()->getCurrentColumn()->setColumnIndex(layers - 2);
  took("nothing new", 50, [](int) {});
  took("everything again", 50, [&](int) { [panel changed:ShellTimeline::Change::Cells]; });
  app()->getCurrentFrame()->setFrame(0);
  took("the next frame", 40, [&](int) { panel.timeline->setCurrentRow(panel.timeline->currentRow() + 1); });
  took("another part of it", 50, [&](int i) { panel.timeline->setCurrentRow(i % 2 ? 10 : count - 10); });
  app()->getCurrentFrame()->setFrame(0);
  took("another layer of the same level", 50, [&](int i) { panel.timeline->setCurrentColumn(i % 2 ? 1 : layers - 2); });
  // (other options and another palette, or none. In turn with the empty one on
  // top, and with one that is far away)
  took("another layer, and no level in every other", 50, [&](int i) { panel.timeline->setCurrentColumn(layers - 1 - i % 2); });
  took("the same, far away", 50, [&](int i) { panel.timeline->setCurrentColumn(i % 2 ? 0 : layers - 2); });
  // the same tool with other options, and another palette
  for (int t : {TZP_XSHLEVEL, OVL_XSHLEVEL}) {
    TXshLevel *other = scene()->createNewLevel(t);
    if (!other || !other->getSimpleLevel()) continue;
    TXshSimpleLevel *sl = other->getSimpleLevel();
    sl->setFrame(TFrameId(1), sl->createEmptyFrame());
    x->setCell(0, layers - 1, TXshCell(other, TFrameId(1)));
    app()->getCurrentXsheet()->notifyXsheetChanged();
    took(t == TZP_XSHLEVEL ? "a vector layer and a Toonz raster one in turn" : "a vector layer and a raster one in turn", 50,
         [&](int i) { panel.timeline->setCurrentColumn(layers - 1 - i % 2); });
    x->clearCells(0, layers - 1);
    app()->getCurrentXsheet()->notifyXsheetChanged();
  }
}
int type(const S &t) {
  return t == "vector" ? PLI_XSHLEVEL : t == "toonz" ? TZP_XSHLEVEL : OVL_XSHLEVEL;
}
std::pair<int, int> cellAt(const S &rc) {
  return {std::atoi(rc.c_str()), std::atoi(rc.c_str() + rc.find(',') + 1)};
}
void selectCells(int r0, int c0, int r1, int c1) {
  app()->getCurrentFrame()->setFrame(r0);
  app()->getCurrentColumn()->setColumnIndex(c0);
  app()->getCellSelection()->selectNone();
  app()->getCellSelection()->select(r0, c0, r1, c1);
  app()->getCellSelection()->makeCurrent();
}
// down at the first, through the others, up
S pointerOnCells(ShellTimeline::Grip grip, const S &keys, const std::vector<std::pair<int, int>> &cells) {
  ShellTimeline::Keys k;
  k.shift   = keys.find('s') != S::npos;
  k.command = keys.find('c') != S::npos;
  k.option  = keys.find('a') != S::npos;
  if (!timeline().press(grip, cells[0].first, cells[0].second, k)) return "not taken";
  for (size_t i = 1; i < cells.size(); ++i) timeline().drag(cells[i].first, cells[i].second);
  timeline().release();
  return "";
}
S command(const S &id) {
  static const std::map<S, std::function<TCmdResult()>> commands = {
      {"MI_Copy", [] { return timeline().copy(); }},
      {"MI_Cut", [] { return timeline().cut(); }},
      {"MI_Paste", [] { return timeline().paste(); }},
      {"MI_Clear", [] { return layers().selection().empty() ? timeline().remove() : layers().remove(); }},
      {"MI_Insert", [] { return timeline().insertEmpty(); }},
      {"MI_Duplicate", [] { return timeline().duplicate(); }},
      {"MI_CreateBlankDrawing", [] { return timeline().addBlank(); }},
      {"MI_Reframe1", [] { return timeline().hold(1); }},
      {"MI_Reframe2", [] { return timeline().hold(2); }},
      {"MI_Reframe3", [] { return timeline().hold(3); }},
      {"MI_IncreaseStep", [] { return timeline().holdLonger(); }},
      {"MI_DecreaseStep", [] { return timeline().holdShorter(); }}};
  // (what is selected on the canvas has commands of its own)
  TSelection *selection = app()->getCurrentSelection()->getSelection();
  if (selection && selection != app()->getCellSelection() && selection != app()->getColumnSelection() &&
      app()->getCurrentSelection()->isCommandEnabled(id)) {
    TCommandTable::instance()->execute(id.c_str());
    return "";
  }
  const auto c = commands.find(id);
  if (c == commands.end()) return "no such command";
  const TCmdResult r = c->second();
  return r.error.empty() ? "" : "told: " + text(r.error);
}
S newLevel(const S &kind, const S &name, int from, int to, int step, int inc) {
  TLevelCmd::TNewLevel p;
  p.type = type(kind), p.name = ::to_wstring(name);
  p.from = from, p.to = to, p.step = step, p.inc = inc;
  p.dpi = 40, p.resolution = TDimension(80, 40);
  p.folder = scene()->getDefaultLevelPath(p.type).getParentDir();
  p.format = text(Preferences::instance()->getStringValueW(DefRasterFormat));
  bool isTaken;
  const TXsheetCmdContext &ctx = app()->getXsheetCmdContext();
  return TLevelCmd::checkNewLevel(p, ctx, isTaken) && TLevelCmd::createLevel(p, ctx) ? "true" : "false";
}

S copies() {
  NSString *support = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory,
                                                          NSUserDomainMask, YES)
                          .firstObject;
  int folders = 0, drawings = 0;
  for (NSString *f in [NSFileManager.defaultManager
           enumeratorAtPath:[support stringByAppendingPathComponent:@"NextToonz/recovery"]]) {
    folders += [f.lastPathComponent isEqual:@"recovery.xml"];
    drawings += [f.lastPathComponent hasPrefix:@"d"];
  }
  return format("%d copies, %d drawings", folders, drawings);
}

class Driver {
  std::vector<S> m_steps;
  size_t m_at = 0;
  State m_last;

public:
  void begin() {
    std::ifstream f(env("DRIVE_STEPS"));
    for (S line; std::getline(f, line);)
      if (!line.empty() && line[0] != '#' && line.compare(0, 7, "answer ")) m_steps.push_back(line);
    NTCanvasView *v = canvas();
    if (!v || !scene()) {
      say("NO CANVAS OR SCENE");
      _exit(4);
    }
    // the pictures are not to depend on the time of the day
    NSApp.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    // on a screen that has so many pixels to a point
    if (const double ratio = std::atof(env("DRIVE_RATIO").c_str()))
      for (NSScreen *s in NSScreen.screens)
        if (s.backingScaleFactor == ratio && v.window.backingScaleFactor != ratio) {
          [v.window setFrameOrigin:s.visibleFrame.origin];
          break;
        }
    const NSSize window = NSSizeFromString(@(env("DRIVE_WINDOW").c_str()));
    if (window.width > 0) setSize(window);
    hook();
    [v mouseEntered:NSApp.currentEvent];
    after(1, [this] { start(); });  // the window has its size and its screen
  }
  void start() {
    // Of a window that is partly beside the screen the system does not say when
    // a picture was shown
    NSWindow *w = canvas().window;
    if (!NSContainsRect(w.screen.frame, w.frame))
      fprintf(stderr, "driver: THE WINDOW IS PARTLY OFF THE SCREEN: %s of %s\n",
              NSStringFromRect(w.frame).UTF8String,
              NSStringFromRect(w.screen.frame).UTF8String);
    lookFromTheMiddle();
    say("START");
    changes();
    next();
  }
  // of the canvas and a line of 24 points below it, whatever else is in the
  // window; twice, for the tools may then need another width
  static void setSize(NSSize size) {
    for (int i = 0; i < 2; ++i) {
      const NSSize all = canvas().window.contentView.frame.size, now = canvas().frame.size;
      [canvas().window setContentSize:NSMakeSize(size.width + all.width - now.width,
                                                 size.height - 24 + all.height - now.height)];
    }
    NSWindow *w         = canvas().window;
    const NSRect inside = w.screen.visibleFrame;
    [w setFrameTopLeftPoint:NSMakePoint(NSMinX(inside), NSMaxY(inside))];
  }
  // driver.mm's view: half a unit to a point, the origin on a whole one
  void lookFromTheMiddle() {
    NTCanvasView *v    = canvas();
    const NSSize size  = v.bounds.size;
    const double ratio = v.viewport->getDevPixRatio();
    v.viewport->setViewMatrix(
        TTranslation(0.5 * ratio * ((int)size.width % 2), -0.5 * ratio * ((int)size.height % 2)) *
        TScale(2 * ratio));
    drawNow();
    fprintf(stderr, "driver: view %g x %g, ratio %g, a pixel of %g\n", size.width, size.height,
            ratio, v.viewport->getPixelSize());
  }
  void changes() {
    // (a drawing gets its regions as it is first shown)
    drawNow();
    const State s = state();
    for (const auto &e : m_last)
      if (!s.count(e.first)) say("  - " + e.first);
    for (const auto &e : s) {
      const auto was = m_last.find(e.first);
      if (was != m_last.end() && was->second == e.second) continue;
      if (e.first == "file")
        say("  file " + md5(e.second));
      else
        say("  " + e.first + ": " + e.second);
    }
    m_last = s;
  }
  void next() {
    if (m_at >= m_steps.size()) {
      say("DONE");
      // the way a person ends it, to see that it does
      fclose(out);
      out   = fopen("/dev/null", "w");
      reply = "Don’t Save";
      [NSApp terminate:nil];
      return;
    }
    const S line = m_steps[m_at++], quiet = "quiet ";
    const bool isQuiet = line.compare(0, quiet.size(), quiet) == 0;
    const S step       = isQuiet ? line.substr(quiet.size()) : line;
    say(line);
    run(step, [this, isQuiet](const S &r) {
      if (!r.empty()) say("  returned " + r);
      if (!isQuiet) changes();
      after(0.03, [this] { next(); });
    });
  }
  static void after(double seconds, std::function<void()> f) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * 1e9)),
                   dispatch_get_main_queue(), ^{
                     f();
                   });
  }

  void run(const S &step, std::function<void(const S &)> done) {
    const std::vector<S> a = words(step);
    const S &v             = a[0];
    if (v == "pan" || v == "stroke" || v == "zoom" || v == "frames" || v == "play" || v == "marks" ||
        v == "option_drag" || v == "color_drag") {
      timed(v == "option_drag" ? "option" : v == "color_drag" ? "color" : v, std::atoi(a[1].c_str()), std::atoi(a[2].c_str()),
            v == "play" ? 1. / std::atof(a[3].c_str()) : 0.008, done);
      return;
    }
    if (v == "seen") {  // seen <pan|stroke|color> <points> <steps>: until it is on screen (seen.h)
      seen(a[1], std::atoi(a[2].c_str()), std::atoi(a[3].c_str()), done);
      return;
    }
    if (v == "resizing") {  // resizing <times>: seen, to and fro, then the memory
      bringForward();
      resizing(std::atoi(a[1].c_str()), done);
      return;
    }
    if (v == "click" || v == "twice" || v == "choose" || v == "slide" || v == "drag" || v == "hand" || v == "type") {
      const S rest    = step.substr(v.size() + 1);
      const size_t eq = rest.rfind('=');
      const bool isAll = v == "click" || v == "twice";
      const S name    = isAll ? rest : rest.substr(0, eq);
      const S what    = isAll || eq == S::npos ? "" : rest.substr(eq + 1);
      takeFocus();
      after(0.3, [=] {
        NSControl *c = controlOf(frontWindow().contentView, @(name.c_str()));
        if (!c) return done("no such control");
        [c scrollRectToVisible:c.bounds];
        const S error = use(c, v, what);
        after(v == "hand" ? 1.2 : 0.6, [=] {
          done(error.empty() ? said(controlOf(frontWindow().contentView, @(name.c_str())))
                             : error);
        });
      });
      return;
    }
    if (v == "import") {
      const S error = dropFiles("canvas", step.substr(7), true);
      if (!error.empty()) return done(error);
      return after(0.8, [=] { done(""); });
    }
    if (v == "carry") {
      takeFocus();
      return after(0.5, [=] {
        auto isPutBack = std::make_shared<std::atomic<bool>>(false);
        const S error  = carryFiles(a[1], step.substr(v.size() + a[1].size() + 2), isPutBack);
        if (!error.empty()) return done(error);
        after(3.5, [=] { done(*isPutBack ? "another window is there: put back" : ""); });
      });
    }
    if (v == "drop" || v == "over") {
      const S error = dropFiles(a[1], step.substr(v.size() + a[1].size() + 2), v == "drop");
      if (!error.empty()) return done(error);
      return after(0.8, [=] { done(""); });
    }
    if (v == "until") {
      waitFor(@(step.substr(6).c_str()), now() + 60, done);
      return;
    }
    if (v == "look") {  // (what the program has drawn of itself)
      bringForward();
      // (with all of it drawn, and shown)
      after(0.7, [=] {
        whole(now(), [=](double) {
          after(0.3, [=] {
            look(a[1]);
            putBack();
            done("");
          });
        });
      });
      return;
    }
    if (v == "glance") {
      bringForward();
      // (time to get ready for it)
      after(2, [=] {
        NTCanvasView *view = canvas();
        const double ratio = view.viewport->getDevPixRatio(), factor = std::atof(a[3].c_str());
        if (factor != 1) view.viewport->zoom(TPointD(0.5 * view.viewport->size().lx, 0.5 * view.viewport->size().ly), factor);
        view.viewport->pan(ratio * TPointD(std::atof(a[1].c_str()), std::atof(a[2].c_str())));
        [view setValue:@0 forKey:@"_waiting"];
        [view displayLayer:view.layer];
        // nothing else comes on screen before this returns
        usleep(200000);
        look(a[4]);
        putBack();
        done("");
      });
      return;
    }
    if (v == "ended") return ended(now(), done);
    if (v == "playing" || v == "keeps_up") return playing(std::atof(a[1].c_str()), v == "keeps_up", done);
    if (v == "cover") {
      static NSWindow *over;
      if (a[1] == "1") {
        over = [[NSWindow alloc] initWithContentRect:NSInsetRect(canvas().window.frame, -40, -40)
                                           styleMask:NSWindowStyleMaskBorderless
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
        over.releasedWhenClosed = NO;
        over.level              = NSStatusWindowLevel;  // (above what is timed)
        over.backgroundColor    = NSColor.grayColor;
        [over orderFrontRegardless];
      } else
        [over close], over = nil;
      after(1.5, [=] { done(canvas().isSeen ? "seen" : "covered"); });
      return;
    }
    if (v == "mark_twice") {
      takeFocus();
      after(0.3, [=] {
        dragOn(timelinePanel().ruler, {atRuler("moving", timelinePanel().timeline->currentRow())}, 0, false, 2);
        after(0.5, [=] { done(""); });
      });
      return;
    }
    if (v == "mark_right") {
      takeFocus();
      after(0.3, [=] {
        NTTimelinePanel *panel = timelinePanel();
        NSMenu *menu = [panel.ruler menuForEvent:eventOnRuler(NSEventTypeRightMouseDown, a[1], std::atoi(a[2].c_str()))];
        if (menu) sayMenu(menu);
        after(0.7, [=] { done(panel.opacity ? saidOpacity() : ""); });
      });
      return;
    }
    if (v == "mark_drag" || v == "ruler_drag" || v == "cells_drag" || v == "grip_drag" || v == "tab_drag") {
      takeFocus();
      after(0.3, [=] {
        const S error = onLine(a);
        after(0.5, [=] { done(error); });
      });
      return;
    }
    if (v == "layer_drag" || v == "layer_twice") {
      takeFocus();
      after(0.3, [=] {
        S error = onLayers(a, 1);
        if (v == "layer_twice" && error.empty()) error = onLayers(a, 2);
        after(0.6, [=] { done(error); });
      });
      return;
    }
    if (v == "held") {
      // (the panel follows the pointer itself, and what is timed goes on)
      const std::vector<S> drag(a.begin() + 2, a.end());
      after(0.5, [=] {
        look(a[1]);
        NSControl *on   = drag[0] == "mark_drag" ? timelinePanel().ruler : timelinePanel().cells;
        dragOn(on, {}, 0);
      });
      const S error = onLine(drag, true);
      after(1, [=] { done(error); });
      return;
    }
    if (v == "field") {
      takeFocus();
      NSTextField *f = fieldOf(canvas().window.contentView, @(step.substr(6).c_str()));
      if (!f) return done("no such field");
      post(NSEventTypeLeftMouseDown, f, NSMakePoint(NSMidX(f.bounds), NSMidY(f.bounds)));
      post(NSEventTypeLeftMouseUp, f, NSMakePoint(NSMidX(f.bounds), NSMidY(f.bounds)));
      after(0.6, [=] { done(""); });
      return;
    }
    if (v == "hit") {
      takeFocus();
      after(0.3, [=] {
        const S error = hit(a[1], a.size() > 2 ? a[2] : "");
        after(0.6, [=] { done(error); });
      });
      return;
    }
    done(runNow(step, a));
  }

  // What nobody sees is not drawn: in front for the while it takes, but out
  // of the way of the pointer and the keys
  static void bringForward() {
    NSWindow *window          = canvas().window;
    window.ignoresMouseEvents = YES;
    window.level              = NSFloatingWindowLevel;
    [window orderFrontRegardless];
  }
  static void putBack() {
    canvas().window.level = NSNormalWindowLevel;
    [canvas().window orderBack:nil];
  }

  void waitFor(NSString *name, double until, std::function<void(const S &)> done) {
    if (controlOf(frontWindow().contentView, name)) return done("");
    if (now() > until) return done("it does not come");
    after(0.05, [=] { waitFor(name, until, done); });
  }
  void resizing(int left, std::function<void(const S &)> done) {
    if (left % 20 == 0) {
      task_vm_info_data_t info;
      mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
      task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count);
      fprintf(stderr,
              "driver: %d resizes to go, %d x %d: %.0f MB in all, tiles %.0f MB, "
              "copies %.0f MB\n",
              left, canvas().viewport->size().lx, canvas().viewport->size().ly,
              info.phys_footprint / 1e6, canvas().viewport->tileMemory() / 1e6,
              canvas().viewport->copyMemory() / 1e6);
    }
    if (!left) {
      putBack();
      return done("");
    }
    const bool isBig = left % 2;
    setSize(isBig ? NSMakeSize(2400 - left, 1300) : NSMakeSize(700 + left, 500));
    after(0.12, [=] { resizing(left - 1, done); });
  }

  void seen(S what, int points, int steps, std::function<void(const S &)> done) {
    auto *m         = new Seen;
    NSWindow *win   = canvas().window;
    m->window       = win;
    m->what         = "seen, " + what + format(", %d x %d", canvas().viewport->size().lx, canvas().viewport->size().ly);
    const auto onScreen = [=](NSPoint inWindow, double around) {
      const NSPoint p = [win convertPointToScreen:inWindow];
      return CGRectMake(p.x - around, NSScreen.screens[0].frame.size.height - p.y - around, 2 * around, 2 * around);
    };
    // over a square of 200 points again and again; or the middle button, on and on
    m->isPan        = what == "pan";
    const auto spot = [=](int i) {
      return m->isPan ? place(points * i, points * i / 2)
                      : place(points * (i % 20) - 10 * points, 60 * std::sin(0.7 * i));
    };
    m->where = [=](int) { return onScreen(place(0, 0), 100); };
    // the slider Red, to another value each time: what is in the middle of the
    // canvas has to be of the current style
    NSSlider *red    = what == "color" ? (NSSlider *)controlOf(win.contentView, @"Red") : nil;
    m->isEachAnother = red;
    m->act   = [=](int i) {
      if (red) {
        [red setValue:@(i != -2) forKey:@"isDragging"];
        if (i >= 0) red.doubleValue = red.minValue + (red.maxValue - red.minValue) * (i * 37 % steps) / steps;
        if (i != -1) [red sendAction:red.action to:red.target];
        return;
      }
      static const NSEventType pen[]  = {NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp, NSEventTypeLeftMouseDragged},
                               hand[] = {NSEventTypeOtherMouseDown, NSEventTypeOtherMouseUp, NSEventTypeOtherMouseDragged};
      pointer((m->isPan ? hand : pen)[i >= 0 ? 2 : -1 - i], spot(std::max(i, 0)), 0);
    };
    isTiming = true;  // (no waiting between the moves)
    m->measure(steps, [=] {
      isTiming        = false;
      const auto next = done;
      delete m;  // and this with it
      next("");
    });
  }

  void goTo(int frame) {
    if (app()->getCurrentFrame()->getFrame() == frame) return;
    turns.push_back({now()});
    app()->getCurrentFrame()->setFrame(frame);
  }

  // Milliseconds from \p since until all of the picture has been drawn
  void whole(double since, std::function<void(double)> done) {
    if (canvas().needsDisplay || canvas().viewport->isBusy()) {
      after(0.001, [=] { whole(since, done); });
      return;
    }
    done(1000 * (now() - since));
  }

  void ended(double since, std::function<void(const S &)> done) {
    if (!timelinePanel().player.isPlaying) return whole(now(), [=](double) { done("it ended"); });
    if (now() - since > 60) return done("it goes on and on");
    after(0.02, [=] { ended(since, done); });
  }
  // (from an output whose volume is 0)
  void heardAt(double start, std::shared_ptr<double> heard) {
    NTPlayer *player = timelinePanel().player;
    if (!player.isPlaying || !player.sound) return;
    if (player.sound->isSounding() && !player.sound->isWaiting())
      *heard = now() - start;
    else
      after(0.002, [=] { heardAt(start, heard); });
  }
  void playing(double seconds, bool isTold, std::function<void(const S &)> done) {
    bringForward();
    after(0.7, [=] {
      frames.clear();
      turns.clear();
      lastEvent = now();
      isTiming  = true;
      const auto rows = std::make_shared<std::vector<int>>(1, app()->getCurrentFrame()->getFrame());
      const double start = now();
      const int listener = app()->getCurrentFrame()->addListener([rows](TFrameHandleCore::Event) {
        const int row = app()->getCurrentFrame()->getFrame();
        if (row == rows->back()) return;
        rows->push_back(row);
        turns.push_back({lastEvent = now()});
      });
      [timelinePanel().player play:ShellPlayback::How::Loop];
      const double called = now() - start;
      const auto heard    = std::make_shared<double>(-1);
      heardAt(start, heard);
      after(seconds, [=] {
        const double took     = now() - start;
        const bool isSounding = timelinePanel().player.sound && timelinePanel().player.sound->isSounding();
        fprintf(stderr, "driver: play returned after %.1f ms; %s\n", 1000 * called,
                *heard < 0 ? "no sound was heard" : format("the sound is heard after %.0f ms", 1000 * *heard).c_str());
        [timelinePanel().player stop];
        app()->getCurrentFrame()->removeListener(listener);
        const int count = std::max(1, scene()->getFrameCount());
        int leftOut     = 0;
        for (size_t i = 1; i < rows->size(); ++i) leftOut += ((*rows)[i] - (*rows)[i - 1] - 1 + count) % count;
        fprintf(stderr, "driver: played %.1f seconds at %g a second: %d frames gone to, %d left out\n", took,
                timelinePanel().player.playback->rate(), (int)rows->size() - 1, leftOut);
        const S how = format("%s, %s, %s%s", canvas().isSeen ? "seen" : "covered",
                             rows->size() > 3 ? "goes on" : "stands still",
                             leftOut * 5 > (int)rows->size() ? "frames are left out" : "on time",
                             isSounding ? ", sounds" : "");
        whole(now(), [=](double ms) {
          after(0.5, [=] {
            isTiming = false;
            putBack();
            report("playing", ms);
            if (isTold) app()->getCurrentFrame()->setFrame(0);
            done(isTold ? how : "");
          });
        });
      });
    });
  }

  // One event per refresh and a bit more, for as many steps
  void timed(S what, int points, int steps, double every, std::function<void(const S &)> done) {
    bringForward();
    after(0.7, [=] { timedNow(what, points, steps, every, done); });
  }
  void timedNow(S what, int points, int steps, double every, std::function<void(const S &)> done) {
    frames.clear();
    turns.clear();
    frames.reserve(steps + 10);
    lastEvent = now();
    isTiming  = true;
    if (isWatched) watch.start();
    if (what == "stroke") pointer(NSEventTypeLeftMouseDown, place(-points / 2, 0), 0);
    __block int i = 0, changes = 0;
    __block double all = 0, most = 0;
    NSSlider *slider =
        what == "option" || what == "color"
            ? (NSSlider *)controlOf(canvas().window.contentView,
                                    what == "option" ? @"Size Max" : @"Red")
            : nil;
    [slider setValue:@YES forKey:@"isDragging"];
    [NSTimer
        scheduledTimerWithTimeInterval:every
                               repeats:YES
                                 block:^(NSTimer *timer) {
                                   if (i >= steps) {
                                     [timer invalidate];
                                     if (what == "stroke")
                                       pointer(NSEventTypeLeftMouseUp, place(points / 2, 0), 0);
                                     else if (!slider) {
                                       canvas().viewport->settle();
                                       if (changes)
                                         fprintf(stderr, "driver: %d marks set or taken away, %.2f ms, %.2f at most\n",
                                                 changes, all / changes, most);
                                     }
                                     else {
                                       [slider setValue:@NO forKey:@"isDragging"];
                                       // (which makes the undo of it)
                                       if (what == "color")
                                         [slider sendAction:slider.action to:slider.target];
                                       fprintf(
                                           stderr,
                                           "driver: the slider's action %.2f ms, %.2f at most\n",
                                           all / steps, most);
                                     }
                                     watch.stop(what);
                                     whole(now(), [=](double ms) {
                                       after(0.5, [=] {
                                         isTiming = false;
                                         putBack();
                                         report(what, ms);
                                         done("");
                                       });
                                     });
                                     return;
                                   }
                                   ++i;
                                   lastEvent = now();
                                   if (what == "stroke") {
                                     const double t = double(i) / steps;
                                     pointer(
                                         NSEventTypeLeftMouseDragged,
                                         place((t - 0.5) * points, 0.2 * points * std::sin(12 * t)),
                                         0);
                                   } else if (what == "zoom") {
                                     const TDimension size = canvas().viewport->size();
                                     const double by       = 1 + points / 100.;
                                     canvas().viewport->zoom(
                                         TPointD(0.4 * size.lx, 0.6 * size.ly),
                                         i / 20 % 2 ? 1 / by : by);
                                   } else if (what == "frames") {
                                     // (as fast as whole pictures come)
                                     if (!canvas().viewport->isBusy() &&
                                         (turns.empty() || turns.back().whole >= 0))
                                       goTo((app()->getCurrentFrame()->getFrame() + 1) % points);
                                   } else if (what == "marks") {
                                     if (!canvas().viewport->isBusy() &&
                                         (turns.empty() || turns.back().whole >= 0)) {
                                       turns.push_back({now()});
                                       ShellOnionSkin *skin = timelinePanel().onionSkin;
                                       skin->press(app()->getCurrentFrame()->getFrame() + 1 + changes++ % points, false);
                                       skin->release();
                                       const double ms = 1e3 * (now() - turns.back().at);
                                       all += ms, most = std::max(most, ms);
                                     }
                                   } else if (what == "play") {
                                     goTo(i % points);
                                   } else if (slider) {
                                     slider.doubleValue =
                                         slider.minValue +
                                         (slider.maxValue - slider.minValue) *
                                             (0.5 + 0.005 * points * std::sin(0.1 * i));
                                     [slider sendAction:slider.action to:slider.target];
                                     const double ms = 1e3 * (now() - lastEvent);
                                     all += ms, most = std::max(most, ms);
                                   } else {
                                     const double d = (i / 20 % 2 ? -1. : 1.) * points *
                                                      canvas().viewport->getDevPixRatio();
                                     canvas().viewport->pan(TPointD(d, d / 2));
                                   }
                                 }];
  }

  S runNow(const S &step, const std::vector<S> &a) {
    const S &v   = a[0];
    const auto I = [&](size_t i) { return i < a.size() ? std::atoi(a[i].c_str()) : 0; };
    if (v == "press" || v == "hover" || v == "double" || v == "key") drawNow();
    if (v == "undo")
      return TUndoManager::manager()->getCurrentHistoryIndex() == 0
                 ? "nothing"
                 : ([(NTAppDelegate *)NSApp.delegate undoLast:nil], "");
    if (v == "redo") {
      TUndoManager *u = TUndoManager::manager();
      return u->getCurrentHistoryIndex() == u->getHistoryCount()
                 ? "nothing"
                 : ([(NTAppDelegate *)NSApp.delegate redoLast:nil], "");
    }
    if (v == "current") {
      app()->getCurrentFrame()->setFrame(I(1));
      app()->getCurrentColumn()->setColumnIndex(I(2));
    } else if (v == "tool")
      app()->getCurrentTool()->setTool(a[1]);
    else if (v == "press") {
      const bool right = a[1] == "r", middle = a[1] == "m";
      const auto m = modifiers(a[2]);
      pointer(right    ? NSEventTypeRightMouseDown
              : middle ? NSEventTypeOtherMouseDown
                       : NSEventTypeLeftMouseDown,
              place(a[3]), m);
      for (size_t i = 4; i < a.size(); ++i)
        pointer(right    ? NSEventTypeRightMouseDragged
                : middle ? NSEventTypeOtherMouseDragged
                         : NSEventTypeLeftMouseDragged,
                place(a[i]), m);
      pointer(right    ? NSEventTypeRightMouseUp
              : middle ? NSEventTypeOtherMouseUp
                       : NSEventTypeLeftMouseUp,
              place(a.back()), m);
    } else if (v == "hover")
      for (size_t i = 2; i < a.size(); ++i)
        pointer(NSEventTypeMouseMoved, place(a[i]), modifiers(a[1]));
    else if (v == "double") {
      pointer(NSEventTypeLeftMouseDown, place(a[1]), 0, 2);
    } else if (v == "key")
      return key(a[1], a.size() > 2 ? a[2] : "");
    else if (v == "option") {
      const size_t from = step.find(' ') + 1, eq = step.find('=');
      const S name = step.substr(from, eq - from), value = step.substr(eq + 1);
      TTool *t = app()->getCurrentTool()->getTool();
      for (int i = 0; TPropertyGroup *g = t->getProperties(i); ++i)
        if (TProperty *p = g->getProperty(name)) {
          if (auto *e = dynamic_cast<TEnumProperty *>(p))
            e->setValue(::to_wstring(value));
          else if (auto *b = dynamic_cast<TBoolProperty *>(p))
            b->setValue(value != "0");
          else if (auto *d = dynamic_cast<TDoubleProperty *>(p))
            d->setValue(std::atof(value.c_str()));
          else if (auto *n = dynamic_cast<TIntProperty *>(p))
            n->setValue(std::atoi(value.c_str()));
          else if (auto *d = dynamic_cast<TDoublePairProperty *>(p))
            d->setValue({std::atof(value.c_str()), std::atof(value.c_str() + value.find(',') + 1)});
          else if (auto *n = dynamic_cast<TIntPairProperty *>(p))
            n->setValue({std::atoi(value.c_str()), std::atoi(value.c_str() + value.find(',') + 1)});
          else
            return "a kind of property the driver does not know";
          t->onPropertyChanged(name);
          return "";
        }
      return "no such property";
    } else if (v == "style" || v == "newstyle" || v == "newpage" || v == "namestyle" ||
               v == "namepage" || v == "color" || v == "wheel") {
      ShellPalette *p = palette();
      if (!p || p->isEmpty()) return "no palette";
      const S rest = step.size() > v.size() ? step.substr(v.size() + 1) : "";
      bool isDone  = true;
      if (v == "style")
        isDone = p->select(I(1));
      else if (v == "newstyle")
        isDone = p->showPage(I(1)) && p->addStyle();
      else if (v == "newpage")
        isDone = p->addPage();
      else if (v == "namestyle")
        isDone = p->renameStyle(p->current(), ::to_wstring(rest));
      else if (v == "namepage")
        isDone = p->renamePage(I(1), ::to_wstring(rest.substr(rest.find(' ') + 1)));
      else {
        const char *at = rest.c_str();
        for (int n[4]; isDone && nextNumbers(at, n, v == "color" ? 4 : 3);) {
          while (*at == ' ') ++at;
          for (bool isDragging : {true, false})
            if (isDragging || !*at) {
              isDone = v == "color"
                           ? p->setColor(TPixel32(n[0], n[1], n[2], n[3]), isDragging)
                           : p->setWheelColor({n[0], n[1], n[2]}, isDragging);
              drawNow();
            }
        }
      }
      if (!isDone) return "it was not done";
      say("  palette " +
          paletteState(*app()->getPaletteController()->getCurrentLevelPalette()));
    } else if (v == "newlevel")
      return newLevel(a[1], a[2], I(3), I(4), I(5), I(6));
    else if (v == "newdefault")
      return layers().add(type(a[1])) ? "true" : "false";
    else if (v == "columns") {
      std::set<int> chosen;
      for (size_t i = 1; i < a.size(); ++i) {
        if (I(i) < app()->getCurrentXsheet()->getXsheet()->getColumnCount()) chosen.insert(I(i));
      }
      app()->setCurrentColumn(I(1));
      app()->getColumnSelection()->makeCurrent();
      app()->getColumnSelection()->select(chosen);
    } else if (v == "movecolumns") {
      if (app()->getCurrentXsheet()->getXsheet()->isColumnEmpty(I(1)) || !layers().press(I(1))) return "nothing there to hold";
      for (size_t i = 2; i < a.size(); ++i) layers().drag(I(i));
      layers().release();
    } else if (v == "namecolumn") {
      const size_t at = step.find(' ', v.size() + 1);
      if (!layers().rename(I(1), at == S::npos ? L"" : ::to_wstring(step.substr(at + 1)))) return "nothing";
    } else if (v == "expression") {
      TDoubleKeyframe k;
      k.m_frame = 0, k.m_type = TDoubleKeyframe::Expression;
      k.m_expressionText = step.substr(step.find(' ', v.size() + 1) + 1);
      TXsheet *sheet     = app()->getCurrentXsheet()->getXsheet();
      sheet->getStageObject(TStageObjectId::ColumnId(I(1)))->getParam(TStageObject::T_Y)->setKeyframe(k);
      app()->getCurrentXsheet()->notifyXsheetChanged();
    } else if (v == "cells")
      selectCells(I(1), I(2), I(3), I(4));
    else if (v == "point" || v == "grab") {
      std::vector<std::pair<int, int>> cells;
      for (size_t i = 2; i < a.size(); ++i) cells.push_back(cellAt(a[i]));
      return pointerOnCells(v == "grab" ? ShellTimeline::Grip::Block : ShellTimeline::Grip::Cell, a[1], cells);
    } else if (v == "extend") {
      selectCells(I(1), I(2), I(3), I(4));
      if (I(5) && I(6)) return "the timeline does not do that";
      std::vector<std::pair<int, int>> cells = {{I(6) ? std::max(0, I(1) - 1) : I(3) + 1, I(2)}};
      for (size_t i = 7; i < a.size(); ++i) cells.push_back({I(i), I(2)});
      return pointerOnCells(I(6) ? ShellTimeline::Grip::Start : ShellTimeline::Grip::End, I(5) ? "-" : "c", cells);
    } else if (v == "move") {
      selectCells(I(1), I(2), I(3), I(4));
      // held by a cell that is not empty, as it has to be; to the same places
      std::vector<std::pair<int, int>> cells;
      TXsheet *x = app()->getCurrentXsheet()->getXsheet();
      for (int r = I(1); r <= I(3) && cells.empty(); ++r)
        for (int c = I(2); c <= I(4) && cells.empty(); ++c)
          if (!x->getCell(r, c).isEmpty()) cells.push_back({r, c});
      if (cells.empty()) return "nothing there to hold";
      const int dr = cells[0].first - I(1), dc = cells[0].second - I(2);
      for (size_t i = 6; i < a.size(); ++i) {
        const auto to = cellAt(a[i]);
        cells.push_back({to.first + dr, to.second + dc});
      }
      return pointerOnCells(ShellTimeline::Grip::Block, a[5], cells);
    } else if (v == "toggle") {
      const ShellTimelineLayer layer = timeline().layer(I(2));
      return (a[1] == "lock" ? timeline().setLocked(I(2), !layer.isLocked) : timeline().setVisible(I(2), !layer.isVisible)) ? "" : "not taken";
    } else if (v == "lock") {
      TXshColumn *column = app()->getCurrentXsheet()->getXsheet()->getColumn(I(1));
      if (!column) return "no column";
      column->lock(I(2));
    } else if (v == "flip")
      timeline().setHorizontal(!timeline().isHorizontal());
    else if (v == "mark") {
      const bool isTaken = onionSkin().press(I(2), a[1] == "fixed");
      if (!isTaken) app()->getCurrentFrame()->setFrame(std::max(0, I(2)));  // as elsewhere on the ruler
      for (size_t i = 3; i < a.size(); ++i)
        if (isTaken)
          onionSkin().drag(I(i));
        else
          app()->getCurrentFrame()->setFrame(std::max(0, I(i)));
      onionSkin().release();
    } else if (v == "opacity") {
      ShellOnionMark mark;
      mark.row = I(2), mark.isFixed = a[1] == "fixed";
      return (a[3] == "auto" ? onionSkin().setAutomatic(mark) : onionSkin().setOpacity(mark, I(3) / 100.)) ? "" : "none there";
    } else if (v == "ruler")
      return onRuler(I(1), step.substr(step.find(' ', 6) + 1));
    else if (v == "range") {
      if (!playback().press(I(1))) return "not an end of it";
      for (size_t i = 2; i < a.size(); ++i) playback().drag(I(i));
      playback().release();
    } else if (v == "played")
      return played(a[1] == "loop" ? ShellPlayback::How::Loop : ShellPlayback::How::Once, a.size() > 2 ? I(2) : 0);
    else if (v == "do")
      return command(a[1]);
    else if (v == "watch") {
      isWatched = I(1);
    } else if (v == "pref") {
      Preferences *p = Preferences::instance();
      if (a[1] == "levelType")
        p->setValue(DefLevelType, type(a[2]), false);
      else if (a[1] == "deleteShifts" || a[1] == "pasteOverwrites" || a[1] == "dragColumns" || a[1] == "animationSheet")
        p->setValue(a[1] == "deleteShifts"      ? deleteCommandBehavior
                    : a[1] == "pasteOverwrites" ? pasteCellsBehavior
                    : a[1] == "animationSheet"  ? NumberingSystem
                                                : DragCellsBehaviour,
                    I(2), false);
      else if (a[1] == "onionSkin" || a[1] == "onionPlaying" || a[1] == "rewind")
        p->setValue(a[1] == "rewind"      ? rewindAfterPlayback
                    : a[1] == "onionSkin" ? onionSkinEnabled
                                          : onionSkinDuringPlayback,
                    I(2) != 0, false);
      else if (a[1] == "moveExpressions")
        return "";  // (it asks however that is set, and has nothing else of it)
      else if (a[1] == "autoStretch" || a[1] == "autoRenumber")
        p->setValue(a[1] == "autoStretch" ? EnableAutoStretch : EnableAutoRenumber, I(2) != 0, false);
      else
        return "no such preference";
    } else if (v == "saveall")
      return
          [(NTAppDelegate *)NSApp.delegate saveSceneAs:@((env("DRIVE_WORK") + "/" + a[1]).c_str())]
              ? "true"
              : "false";
    else if (v == "reply")
      reply = step.substr(6);
    else if (v == "file")
      file = env("DRIVE_WORK") + "/" + step.substr(5);
    else if (v == "duplicate") {
      NSString *from = @((env("DRIVE_WORK") + "/" + a[1]).c_str()), *to = @((env("DRIVE_WORK") + "/" + a[2]).c_str());
      [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent
                              withIntermediateDirectories:YES attributes:nil error:nil];
      return [NSFileManager.defaultManager copyItemAtPath:from toPath:to error:nil] ? "" : "not copied";
    }
    else if (v == "grow")
      return truncate((env("DRIVE_WORK") + "/" + a[1]).c_str(), off_t(I(2)) << 20) ? "not there" : "";
    else if (v == "slow")
      slower = I(1);
    else if (v == "pinch_line" || v == "wheel_line") {
      NTTimelinePanel *panel = timelinePanel();
      NTDrivenEvent *e       = [[NTDrivenEvent alloc] init];
      const bool isPinch     = v == "pinch_line";
      e.at                   = [panel.ruler convertPoint:atRuler("numbers", I(2)) toView:nil];
      e.by                   = std::atof(a[1].c_str()) - (isPinch ? 1 : 0);
      if (isPinch)
        [panel.cells magnifyWithEvent:e];
      else
        [panel.cells scrollWheel:e];
      return format("a frame is %g wide; %d is seen at %g", panel.frameWidth, I(2) + 1,
                    panel.places.x(I(2)) - NSMinX(panel.seen));
    } else if (v == "right")
      return menuOnLine(a[1]);
    else if (v == "layer_right")
      return menuOnLayer(I(1));
    else if (v == "pick")
      return menu(step.substr(5), timelinePanel().rulerMenu);
    else if (v == "mark_point") {
      [timelinePanel().ruler mouseMoved:eventOnRuler(NSEventTypeMouseMoved, a[1], I(2))];
      NSString *advice = timelinePanel().ruler.toolTip;
      return advice ? [advice stringByReplacingOccurrencesOfString:@"\n" withString:@" / "].UTF8String : "nothing";
    } else if (v == "mark_opacity") {
      if (!timelinePanel().opacity) return "not shown";
      NSView *in = timelinePanel().opacity.contentViewController.view;
      if (a[1] == "auto")
        [(NSButton *)controlOf(in, @"Auto") performClick:nil];
      else {
        NSSlider *slider    = (NSSlider *)controlOf(in, @"Opacity");
        slider.integerValue = I(1);
        [slider sendAction:slider.action to:slider.target];
      }
      return saidOpacity();
    }
    else if (v == "menu")
      return menu(step.substr(5));
    else if (v == "dark")
      NSApp.appearance = [NSAppearance appearanceNamed:I(1) ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
    else if (v == "line")
      sayLine();
    else if (v == "sample")
      std::system(format("/usr/bin/sample %d %g 1 -file '%s/%s.txt' > /dev/null 2>&1 &", getpid(),
                         std::atof(a[1].c_str()), env("DRIVE_FILES").c_str(), a[2].c_str())
                      .c_str());
    else if (v == "line_times")
      timeLine(I(1), I(2));
    else if (v == "says")
      return said(controlOf(frontWindow().contentView, @(step.substr(5).c_str())));
    else if (v == "files") {
      NSString *folder =
          @((env("DRIVE_WORK") + "/reference_project/" + a[1]).c_str());
      NSArray *names = [[NSFileManager.defaultManager contentsOfDirectoryAtPath:folder error:nil]
          sortedArrayUsingSelector:@selector(compare:)];
      return names.count ? S([names componentsJoinedByString:@" "].UTF8String) : "nothing";
    } else if (v == "note") {
      NSTextField *f = noteOf(frontWindow().contentView, @(step.substr(5).c_str()));
      return f ? S(f.stringValue.UTF8String) : "no such note";
    } else if (v == "size")
      setSize(NSMakeSize(I(1), I(2)));
    else if (v == "middle")
      lookFromTheMiddle();
    else if (v == "remove")
      return std::remove((env("DRIVE_WORK") + "/" + a[1]).c_str()) ? "not there" : "";
    else if (v == "view") {
      const TAffine m       = canvas().viewport->getViewMatrix();
      const TDimension size = canvas().viewport->size();
      return format("%d x %d, ratio %g, view %.6g %.6g %.6g %.6g %.6g %.6g", size.lx, size.ly,
                    canvas().viewport->getDevPixRatio(), m.a11, m.a12, m.a13, m.a21, m.a22, m.a23);
    } else if (v == "window") {
      NSWindow *w = canvas().window;
      if (a.size() > 4) [w setFrame:NSMakeRect(I(1), I(2), I(3), I(4)) display:YES];
      const NSRect f = w.frame;
      return format("%g %g %g %g, zoom %d", f.origin.x, f.origin.y, f.size.width, f.size.height,
                    int(canvas().viewport->gesture()));
    } else if (v == "menus") {
      sayMenu(NSApp.mainMenu);
    } else if (v == "copy") {
      ShellRecovery *recovery = ((NTAppDelegate *)NSApp.delegate).recovery;
      recovery->setDelay(0);
      double longest = 0;
      for (bool goesOn = true; goesOn;) {
        const auto t = std::chrono::steady_clock::now();
        goesOn       = recovery->work() < 1;
        longest      = std::max(longest, std::chrono::duration<double, std::milli>(
                                        std::chrono::steady_clock::now() - t).count());
        recovery->finish();
      }
      fprintf(stderr, "driver: copied, never more than %.2f ms at a time\n", longest);
      recovery->finish();
      recovery->setDelay(-1);
      return copies();
    } else if (v == "copies") {
      ((NTAppDelegate *)NSApp.delegate).recovery->finish();
      return copies();
    } else if (v == "killed") {
      say("DONE");
      fflush(nullptr);
      kill(getpid(), SIGKILL);
    } else if (v == "fullscreen")
      [canvas().window setFrame:NSScreen.mainScreen.frame display:YES];
    else
      return "unknown step";
    return "";
  }
};

// Before the application asks anything, which it may as it starts
void readAnswers() {
  std::ifstream f(env("DRIVE_STEPS"));
  for (S line; std::getline(f, line);)
    if (!line.compare(0, 7, "answer ") && line.find("=>") != S::npos)
      answers.push_back({line.substr(7, line.find("=>") - 7), line.substr(line.find("=>") + 2)});
}

// no place in the Dock, and the focus stays where it is
void stayBehind() {
  method_setImplementation(class_getInstanceMethod(objc_getClass("NSAlert"), @selector(runModal)),
                           (IMP)answer);
  method_setImplementation(class_getInstanceMethod(NSEvent.class, @selector(buttonNumber)),
                           (IMP)middleButton);
  for (Class c : {objc_getClass("NSSavePanel"), objc_getClass("NSOpenPanel")}) {
    class_replaceMethod(c, @selector(runModal), (IMP)answerPanel, "q@:");
    class_replaceMethod(c, @selector(URL), (IMP)answerURL, "@@:");
    if (c == NSOpenPanel.class) class_replaceMethod(c, @selector(URLs), (IMP)answerURLs, "@@:");
  }
  Class app      = objc_getClass("NSApplication");
  Method p       = class_getInstanceMethod(app, @selector(setActivationPolicy:));
  static IMP old = method_getImplementation(p);
  method_setImplementation(p, imp_implementationWithBlock(^BOOL(id me, NSInteger) {
                             return ((BOOL (*)(id, SEL, NSInteger))old)(
                                 me, @selector(setActivationPolicy:),
                                 NSApplicationActivationPolicyAccessory);
                           }));
  activate =
      method_setImplementation(class_getInstanceMethod(app, @selector(activateIgnoringOtherApps:)),
                               imp_implementationWithBlock(^(id, BOOL){
                               }));
}

__attribute__((constructor)) void start() {
  unsetenv("DYLD_INSERT_LIBRARIES");
  if (env("DRIVE_STEPS").empty()) return;
  out = fopen(getenv("DRIVE_LOG"), "w");
  if (!out) return;
  // the Mac this runs on is in somebody's home
  setenv("NEXTTOONZ_VOLUME", "0", 1);
  stayBehind();
  // (not here: what is global is made after this)
  [NSNotificationCenter.defaultCenter
      addObserverForName:NSApplicationWillFinishLaunchingNotification
                  object:nil
                   queue:nil
              usingBlock:^(NSNotification *) { readAnswers(); }];
  [NSNotificationCenter.defaultCenter
      addObserverForName:NSApplicationWillTerminateNotification
                  object:nil
                   queue:nil
              usingBlock:^(NSNotification *) {
                say("DONE");  // (chosen in a step, or the end of them)
                atexit([] { fprintf(stderr, "driver: closed\n"); });
              }];
  [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidFinishLaunchingNotification
                                                  object:nil
                                                   queue:nil
                                              usingBlock:^(NSNotification *) {
                                                Driver::after(1, [] { (new Driver)->begin(); });
                                              }];
}

}  // namespace
