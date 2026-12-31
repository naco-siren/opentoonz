#import "ntcanvasview.h"

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#import "nttilerenderer.h"

#include "shell/shellviewport.h"
#include "tools/cursors.h"

#include <algorithm>
#include <cmath>

namespace {

// Qt's numbers for the keys the tools know (tools/toolevents.h)
int toolKey(NSEvent *event) {
  // without the modifiers but Shift, which also makes ! of 1
  NSString *letters = event.charactersIgnoringModifiers;
  if (letters.length == 0) return TKeyEvent::Key_None;
  const unichar c = [letters characterAtIndex:0];
  switch (c) {
  case NSUpArrowFunctionKey:
    return TKeyEvent::Key_Up;
  case NSDownArrowFunctionKey:
    return TKeyEvent::Key_Down;
  case NSLeftArrowFunctionKey:
    return TKeyEvent::Key_Left;
  case NSRightArrowFunctionKey:
    return TKeyEvent::Key_Right;
  case NSHomeFunctionKey:
    return TKeyEvent::Key_Home;
  case NSEndFunctionKey:
    return TKeyEvent::Key_End;
  case NSPageUpFunctionKey:
    return TKeyEvent::Key_PageUp;
  case NSPageDownFunctionKey:
    return TKeyEvent::Key_PageDown;
  case NSInsertFunctionKey:
    return TKeyEvent::Key_Insert;
  case NSDeleteFunctionKey:
    return TKeyEvent::Key_Delete;
  case NSDeleteCharacter:  // the key above Return
  case NSBackspaceCharacter:
    return TKeyEvent::Key_Backspace;
  case NSCarriageReturnCharacter:
    return TKeyEvent::Key_Return;
  case NSEnterCharacter:
    return TKeyEvent::Key_Enter;
  case 0x1b:
    return TKeyEvent::Key_Escape;
  default:
    if (c >= NSF1FunctionKey && c <= NSF35FunctionKey)
      return TKeyEvent::Key_F1 + (c - NSF1FunctionKey);
    if (c >= 0x20 && c < 0x7f) return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    return TKeyEvent::Key_None;
  }
}

// Command is the tools' Ctrl, as in the Qt application
int toolModifiers(NSEventModifierFlags flags) {
  int m = TKeyEvent::NoModifier;
  if (flags & NSEventModifierFlagShift) m |= TKeyEvent::ShiftModifier;
  if (flags & NSEventModifierFlagCommand) m |= TKeyEvent::CtrlModifier;
  if (flags & NSEventModifierFlagOption) m |= TKeyEvent::AltModifier;
  if (flags & NSEventModifierFlagControl) m |= TKeyEvent::MetaModifier;
  return m;
}

// So many pictures may be on their way to the screen. More would only be
// older when they get there, and the wait for a free one would hold up the
// events.
const int kMostWaiting = 2;

TKeyEvent toolKeyEvent(NSEvent *event) {
  TKeyEvent e;
  e.m_key       = toolKey(event);
  e.m_modifiers = toolModifiers(event.modifierFlags);
  for (NSUInteger i = 0; i < event.characters.length; ++i) {
    const unichar c = [event.characters characterAtIndex:i];
    // the function keys have no text
    if (c < 0xF700 || c > 0xF8FF) e.m_text += wchar_t(c);
  }
  return e;
}

}  // namespace

@implementation NTCanvasView {
  NTTileRenderer *_renderer;
  int _waiting;  // pictures on their way to the screen
  bool _isLate;  // something changed since and has not been drawn
  bool _isShown;  // the layer has the renderer's last picture
  int _lateNumber, _redrawNumber;
  double _drawing;  // how long that took of late, in seconds
  NSCursor *_cursor;
  TMouseEvent::Buttons _buttons;  // that are down
  NSEventModifierFlags _flags;
  // of a pinch: which of the two it is, once it is clear
  bool _isZooming, _isTurning;
  double _zoomed, _turned;
}

- (instancetype)initWithFrame:(NSRect)frame renderer:(NTTileRenderer *)renderer {
  if (!(self = [super initWithFrame:frame])) return nil;
  _renderer = renderer;
  _cursor   = NSCursor.arrowCursor;
  _buttons  = TMouseEvent::NoButton;

  self.wantsLayer                = YES;
  self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                         NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
  [self registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
  return self;
}

//------------------------------------------------------------------------------
// Files from elsewhere: to the current cell

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)drag {
  return _importing.mayImport && [NTImport filesOf:drag] ? NSDragOperationCopy
                                                         : NSDragOperationNone;
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)drag {
  NSArray<NSURL *> *files = [NTImport filesOf:drag];
  if (!files || !_importing.mayImport) return NO;
  [_importing importDropped:files];
  return YES;
}

//------------------------------------------------------------------------------
// The picture

- (CALayer *)makeBackingLayer {
  CAMetalLayer *layer   = [CAMetalLayer layer];
  layer.device          = _renderer->device();
  layer.pixelFormat     = NTTileRenderer::kPixelFormat;
  layer.opaque          = YES;
  layer.colorspace      = nil;  // no colour matching, as the Qt application
  layer.contentsGravity = kCAGravityTopLeft;
  return layer;
}

- (BOOL)isOpaque {
  return YES;
}
- (BOOL)isFlipped {
  return YES;
}
- (BOOL)wantsUpdateLayer {
  return YES;
}

- (void)setViewport:(ShellViewport *)viewport {
  _viewport = viewport;
  [self sizeChanged];
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self sizeChanged];
}

// another screen, or the same one with another resolution
- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  [self sizeChanged];
}

- (void)sizeChanged {
  const NSSize size   = [self convertSizeToBacking:self.bounds.size];
  const CGFloat ratio = self.window ? self.window.backingScaleFactor : 1;
  CAMetalLayer *layer = (CAMetalLayer *)self.layer;
  layer.contentsScale = ratio;
  const TDimension now =
      TDimension((int)std::lround(std::fabs(size.width)), (int)std::lround(std::fabs(size.height)));
  if (now.lx < 1 || now.ly < 1) return;
  layer.drawableSize = CGSizeMake(now.lx, now.ly);
  _isShown           = false;
  if (_viewport) _viewport->resize(now, ratio);
  self.needsDisplay = YES;
}

// Before each refresh of the screen that something changed for, once. (Not
// updateLayer: AppKit calls that for its own layers, and not for this one.)
- (void)displayLayer:(CALayer *)of {
  if (_waiting >= kMostWaiting && !self.inLiveResize) {
    if (_isLate) return;
    _isLate = true;  // as soon as one of them has been shown
    // (and should nobody say so, a while later all the same)
    const int number        = ++_lateNumber;
    NTCanvasView *__weak me = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 4), dispatch_get_main_queue(), ^{
      [me giveUpWaiting:number];
    });
    return;
  }
  const double start = CACurrentMediaTime();
  if (!_viewport || !_renderer->queue() || !_viewport->draw()) return;
  CAMetalLayer *layer = (CAMetalLayer *)self.layer;
  // The same again, as while the tiles of another frame are being drawn, would
  // only keep the next picture waiting behind it
  if (_isShown && !self.inLiveResize &&
      !_renderer->isNew(_viewport->shown(), _viewport->background()))
    return;

  id<CAMetalDrawable> drawable = [layer nextDrawable];
  if (!drawable) return;
  ++_waiting;
  NTCanvasView *__weak me = self;
  [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
    const bool isDropped = shown.presentedTime == 0;  // it never got there
    dispatch_async(dispatch_get_main_queue(), ^{
      if (isDropped) [me wasDropped];
      [me wasShown];
    });
  }];
  id<MTLCommandBuffer> commands =
      _renderer->draw(_viewport->shown(), _viewport->background(), drawable.texture);

  // While the window is being resized its edge and the picture move together
  layer.presentsWithTransaction = self.inLiveResize;
  if (!self.inLiveResize) [commands presentDrawable:drawable];
  [commands commit];
  _isShown = true;
  if (self.inLiveResize) {
    [commands waitUntilScheduled];
    [drawable present];
  }
  _drawing = std::max(0.9 * _drawing, CACurrentMediaTime() - start);
}

- (BOOL)isSeen {
  return (self.window.occlusionState & NSWindowOcclusionStateVisible) != 0;
}

- (BOOL)isUpToDate {
  return _viewport && !_isLate && !self.needsDisplay && !_viewport->isBusy();
}

// A picture that comes all at once is shown as soon as it is there. AppKit
// would have it wait for the next refresh of the screen, and it would be seen
// at the one after that
- (void)tilesAreReady {
  if (_viewport && _viewport->isHeld() && _waiting < kMostWaiting)
    [self displayLayer:self.layer];
  else
    self.needsDisplay = YES;
}

- (void)redrawIn:(double)seconds {
  const int number        = ++_redrawNumber;
  NTCanvasView *__weak me = self;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * NSEC_PER_SEC)),
                 dispatch_get_main_queue(), ^{
                   [me redrawNumber:number];
                 });
}
- (void)redrawNumber:(int)number {
  if (number == _redrawNumber) self.needsDisplay = YES;
}

- (void)giveUpWaiting:(int)number {
  if (!_isLate || number != _lateNumber) return;
  _waiting = 0;
  [self wasShown];
}

- (void)wasDropped {
  _isShown = false;
}

- (void)wasShown {
  if (_waiting > 0) --_waiting;
  if (!_isLate) return;
  if (self.inLiveResize) {
    _isLate           = false;
    self.needsDisplay = YES;
    return;
  }
  // AppKit would have it drawn at the next refresh. Where a picture takes a
  // little more than two of them to be shown (it depends on when the program
  // was started) that is too late, and every third would be lost. So: as late
  // as it still is in time for the refresh after the one that is taken, to
  // which it has to be done a refresh and some milliseconds before
  const double refresh    = 1. / std::max<NSInteger>(30, self.window.screen.maximumFramesPerSecond);
  const double wait       = refresh - 0.006 - _drawing;
  NTCanvasView *__weak me = self;
  const auto draw         = ^{
    [me drawLate];
  };
  if (wait > 0.001)
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(wait * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), draw);
  else
    draw();
}
- (void)drawLate {
  if (!_isLate) return;
  _isLate = false;
  [self displayLayer:self.layer];
}

//------------------------------------------------------------------------------
// The pointer

- (NSPoint)placeOf:(NSEvent *)event {
  return [self convertPoint:event.locationInWindow fromView:nil];
}

// \p button caused it
- (TMouseEvent)toolEvent:(NSEvent *)event button:(TMouseEvent::Button)button {
  const NSPoint p    = [self placeOf:event];
  const double ratio = _viewport->getDevPixRatio();
  TMouseEvent e;
  e.m_mousePos                     = TPointD(p.x, p.y);
  e.m_pos                          = TPointD(p.x * ratio, _viewport->size().ly - 1 - p.y * ratio);
  e.m_button                       = button;
  e.m_buttons                      = _buttons;
  const NSEventModifierFlags flags = event.modifierFlags;
  e.setModifiers((flags & NSEventModifierFlagShift) != 0, (flags & NSEventModifierFlagOption) != 0,
                 (flags & NSEventModifierFlagCommand) != 0);
  // A pen's events are the mouse's, with what the pen says beside. (Written
  // from the documentation: there was no tablet to try it with.)
  switch (event.type) {
  case NSEventTypeLeftMouseDown:
  case NSEventTypeLeftMouseDragged:
  case NSEventTypeLeftMouseUp:
  case NSEventTypeRightMouseDown:
  case NSEventTypeRightMouseDragged:
  case NSEventTypeRightMouseUp:
  case NSEventTypeOtherMouseDown:
  case NSEventTypeOtherMouseDragged:
  case NSEventTypeOtherMouseUp:
  case NSEventTypeMouseMoved:
    if (event.subtype == NSEventSubtypeTabletPoint) {
      e.m_isTablet = true;
      e.m_pressure = event.pressure;
    }
    break;
  default:
    break;
  }
  return e;
}

- (void)down:(TMouseEvent::Button)button event:(NSEvent *)event {
  if (!_viewport) return;
  _buttons |= button;
  const TMouseEvent e = [self toolEvent:event button:button];
  // the second press of a double click is one, and no press
  if (event.clickCount > 0 && event.clickCount % 2 == 0)
    _viewport->doubleClick(e);
  else
    _viewport->press(e);
}

- (void)up:(TMouseEvent::Button)button event:(NSEvent *)event {
  if (!_viewport) return;
  _buttons &= ~button;
  _viewport->release([self toolEvent:event button:button]);
}

- (void)moved:(NSEvent *)event {
  if (_viewport) _viewport->move([self toolEvent:event button:TMouseEvent::NoButton]);
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  return NO;  // the click that brings the window to the front draws nothing
}

- (void)mouseDown:(NSEvent *)event {
  [self.window makeFirstResponder:self];
  // Control and a click is the other button's, until this one is up
  const bool isOther = (event.modifierFlags & NSEventModifierFlagControl) != 0;
  [self down:isOther ? TMouseEvent::RightButton : TMouseEvent::LeftButton event:event];
}
- (void)mouseDragged:(NSEvent *)event {
  [self moved:event];
}
- (void)mouseUp:(NSEvent *)event {
  const bool isOther =
      (_buttons & TMouseEvent::RightButton) && !(_buttons & TMouseEvent::LeftButton);
  [self up:isOther ? TMouseEvent::RightButton : TMouseEvent::LeftButton event:event];
}
- (void)rightMouseDown:(NSEvent *)event {
  [self down:TMouseEvent::RightButton event:event];
}
- (void)rightMouseDragged:(NSEvent *)event {
  [self moved:event];
}
- (void)rightMouseUp:(NSEvent *)event {
  [self up:TMouseEvent::RightButton event:event];
}
- (void)otherMouseDown:(NSEvent *)event {
  if (event.buttonNumber == 2) [self down:TMouseEvent::MiddleButton event:event];
}
- (void)otherMouseDragged:(NSEvent *)event {
  if (event.buttonNumber == 2) [self moved:event];
}
- (void)otherMouseUp:(NSEvent *)event {
  if (event.buttonNumber == 2) [self up:TMouseEvent::MiddleButton event:event];
}
- (void)mouseMoved:(NSEvent *)event {
  [self moved:event];
}

- (void)mouseEntered:(NSEvent *)event {
  if (_viewport) _viewport->enter();
  [_cursor set];
}
- (void)mouseExited:(NSEvent *)event {
  if (_viewport) _viewport->leave();
  [NSCursor.arrowCursor set];
}

//------------------------------------------------------------------------------
// The trackpad and the wheel

- (TPointD)devicePlaceOf:(NSEvent *)event {
  const NSPoint p    = [self placeOf:event];
  const double ratio = _viewport->getDevPixRatio();
  return TPointD(p.x * ratio, _viewport->size().ly - p.y * ratio);
}

- (void)scrollWheel:(NSEvent *)event {
  if (!_viewport) return;
  const double ratio = _viewport->getDevPixRatio();
  if (event.hasPreciseScrollingDeltas) {  // two fingers, or a Magic Mouse's one
    _viewport->pan(TPointD(ratio * event.scrollingDeltaX, ratio * event.scrollingDeltaY));
    // the fingers are up, and what follows of itself is over too
    if ((event.phase | event.momentumPhase) & (NSEventPhaseEnded | NSEventPhaseCancelled))
      _viewport->settle();
  } else if (event.scrollingDeltaY != 0)  // a wheel: 120 to a notch, as Qt's
    _viewport->zoom([self devicePlaceOf:event], std::exp(0.001 * 120 *event.scrollingDeltaY));
}

- (BOOL)begins:(NSEvent *)event {
  if (!_viewport) return NO;
  if (event.phase & NSEventPhaseBegan) {
    _isZooming = _isTurning = false;
    _zoomed = _turned = 0;
  }
  if (event.phase & (NSEventPhaseEnded | NSEventPhaseCancelled)) _viewport->settle();
  return YES;
}

// Zooming begins with a fifth, turning with ten degrees, and the one that
// began first keeps the other out: so in the Qt application
- (void)magnifyWithEvent:(NSEvent *)event {
  if (![self begins:event]) return;
  const double by = event.magnification / 1.5;
  if (!_isZooming && !_isTurning) {
    _zoomed += by;
    _isZooming = std::abs(_zoomed) > 0.2;
  }
  if (_isZooming && by > -0.9) _viewport->zoom([self devicePlaceOf:event], 1 + by);
}

- (void)rotateWithEvent:(NSEvent *)event {
  if (![self begins:event]) return;
  if (!_isZooming && !_isTurning) {
    _turned += event.rotation;
    _isTurning = std::abs(_turned) >= 10;
  }
  if (_isTurning)
    _viewport->rotate(_viewport->winToWorld([self devicePlaceOf:event]), event.rotation);
}

//------------------------------------------------------------------------------
// The keys

- (BOOL)acceptsFirstResponder {
  return YES;
}

// Before the menus: what the tool asks for
- (BOOL)performKeyEquivalent:(NSEvent *)event {
  if (_viewport && event.type == NSEventTypeKeyDown && self.window.firstResponder == self) {
    const TKeyEvent key = toolKeyEvent(event);
    if (_viewport->wantsKey(key) && _viewport->keyDown(key, event.isARepeat)) return YES;
  }
  return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent *)event {
  if (!_viewport) return;
  const TKeyEvent key = toolKeyEvent(event);
  if (_viewport->keyDown(key, event.isARepeat)) return;
  // (a key can be only one item's: that one is Backspace, as it is called elsewhere)
  if (!key.hasModifiers() && event.charactersIgnoringModifiers.length &&
      [event.charactersIgnoringModifiers characterAtIndex:0] == NSDeleteFunctionKey &&
      [NSApp sendAction:@selector(deleteSelected:) to:nil from:self])
    return;
  // the menus' plain letters
  if ([NSApp.mainMenu performKeyEquivalent:event]) return;
  if (!key.hasModifiers()) switch (key.key()) {
    case TKeyEvent::Key_Left:
      if (_stepFrame) _stepFrame(-1);
      return;
    case TKeyEvent::Key_Right:
      if (_stepFrame) _stepFrame(1);
      return;
    // as in the timeline, where the first column is at the bottom
    case TKeyEvent::Key_Up:
      if (_stepColumn) _stepColumn(1);
      return;
    case TKeyEvent::Key_Down:
      if (_stepColumn) _stepColumn(-1);
      return;
    default:
      break;
    }
  [super keyDown:event];
}

- (void)keyUp:(NSEvent *)event {
  if (_viewport) _viewport->keyUp(toolKeyEvent(event));
}

- (void)flagsChanged:(NSEvent *)event {
  const struct {
    NSEventModifierFlags flag;
    int key;
  } keys[]                          = {{NSEventModifierFlagShift, TKeyEvent::Key_Shift},
                                       {NSEventModifierFlagCommand, TKeyEvent::Key_Control},
                                       {NSEventModifierFlagOption, TKeyEvent::Key_Alt},
                                       {NSEventModifierFlagControl, TKeyEvent::Key_Meta}};
  const NSEventModifierFlags before = _flags;
  _flags                            = event.modifierFlags;
  if (!_viewport) return;
  for (const auto &k : keys) {
    if (!((before ^ _flags) & k.flag)) continue;
    TKeyEvent e;
    e.m_key       = k.key;
    e.m_modifiers = toolModifiers(_flags);
    if (_flags & k.flag)
      _viewport->keyDown(e);
    else
      _viewport->keyUp(e);
  }
}

//------------------------------------------------------------------------------
// The cursor

// The tools' own pictures are in the Qt application's resources: the
// system's nearest until there are others
- (void)setToolCursor:(int)number {
  NSCursor *cursor;
  switch (number) {
  case ToolCursor::PanCursor:
    cursor = NSCursor.openHandCursor;
    break;
  case ToolCursor::PointingHandCursor:
    cursor = NSCursor.pointingHandCursor;
    break;
  case ToolCursor::ForbiddenCursor:
    cursor = NSCursor.operationNotAllowedCursor;
    break;
  case ToolCursor::CURSOR_DEFAULT:
  case ToolCursor::CURSOR_ARROW:
  case ToolCursor::StrokeSelectCursor:
  case ToolCursor::LevelSelectCursor:
    cursor = NSCursor.arrowCursor;
    break;
  default:
    cursor = NSCursor.crosshairCursor;
    break;
  }
  if (cursor == _cursor) return;
  _cursor         = cursor;
  const NSPoint p = [self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil];
  if (self.window.isKeyWindow && NSMouseInRect(p, self.bounds, self.isFlipped)) [cursor set];
}

@end
