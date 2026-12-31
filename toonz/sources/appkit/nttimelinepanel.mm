#import "nttimelinepanel.h"

#import "nticons.h"
#import "ntonionopacity.h"
#import "ntstrings.h"
#import "nttimelinepicture.h"

#include "toonz/preferences.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace {

const int kLayers      = 6;
const CGFloat kHeaders = 170, kLine = 1, kIcon = 20, kPlay = 24;

NTTimelineLook lookOf(NSView *view) {
  NTTimelineLook look;
  look.isDark = [[view.effectiveAppearance
      bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
      isEqualToString:NSAppearanceNameDarkAqua];
  if (NSColor *accent =
          [NSColor.controlAccentColor colorUsingColorSpace:NSColorSpace.sRGBColorSpace])
    look.accent[0] = accent.redComponent, look.accent[1] = accent.greenComponent,
    look.accent[2] = accent.blueComponent;
  return look;
}

}  // namespace

@interface NTTimelinePanel () <NSTextFieldDelegate>
// The pointer went down there: until it is up it is followed.
- (void)followFrom:(NSEvent *)event onRuler:(BOOL)isOnRuler;
- (void)followLayer:(int)column from:(NSEvent *)event;
- (NSMenu *)menuOfLayer:(int)column;
- (void)renameLayer:(int)column;
- (void)endNames;  // what is typed in is the name
- (void)scroll:(NSEvent *)event;
- (NSCursor *)cursorFor:(NSEvent *)event;
- (NSMenu *)menuAt:(NSPoint)point;  // of the cells
// Where files that are dropped there go. NO: nowhere.
- (BOOL)placeOf:(NSPoint)point row:(int *)row column:(int *)column;
- (NSMenu *)rulerMenuFor:(NSEvent *)event;
- (void)zoomBy:(double)factor at:(NSEvent *)event;
- (void)pointAt:(NSEvent *)event;  // on the ruler; nil: no longer
@property(nonatomic, readonly) NTOnionLook onionLook;
@property(nonatomic, readonly) ShellPlayback::Range range;  // that is played, if one is set
// What the timeline says of it, asked for once after each change of the cells:
// for that it looks at all of them.
- (ShellTimelineLayer)layerAt:(int)column;
@property(nonatomic, readonly) BOOL isCommandDown;
@end

//------------------------------------------------------------------------------

@interface NTTimelineCells : NSControl
@property(nonatomic, weak) NTTimelinePanel *panel;
@end

@implementation NTTimelineCells {
  BOOL _isOver;  // files are, that can be dropped there
  int _dropRow, _dropColumn;
}
- (BOOL)isFlipped {
  return YES;
}
- (void)magnifyWithEvent:(NSEvent *)event {
  [_panel zoomBy:1 + event.magnification at:event];
}
- (void)scrollWheel:(NSEvent *)event {
  if (event.modifierFlags & NSEventModifierFlagCommand)
    [_panel scroll:event];
  else
    [super scrollWheel:event];
}
- (void)drawRect:(NSRect)dirty {
  NTTimelineLook look = lookOf(self);
  look.isCommandDown  = _panel.isCommandDown;
  if (_panel.timeline)
    ntDrawTimelineCells(NSGraphicsContext.currentContext.CGContext, dirty, *_panel.timeline,
                        _panel.places, look,
                        [self](int column) { return [self->_panel layerAt:column]; });
  if (!_isOver) return;
  const NSRect cell  = NSInsetRect([self dropCell], 1, 1);
  NSBezierPath *line = [NSBezierPath bezierPathWithRoundedRect:cell xRadius:3 yRadius:3];
  line.lineWidth     = 2;
  [NSColor.controlAccentColor set];
  [line stroke];
}

//------------------------------------------------------------------------------
// Files from elsewhere: to the cell they are dropped on

- (NSRect)dropCell {
  const ShellTimelineLayout places = _panel.places;
  return NSMakeRect(places.x(_dropRow), places.y(_dropColumn), places.frameWidth,
                    places.layerHeight);
}
- (void)showDropAt:(int)row column:(int)column on:(BOOL)on {
  if (_isOver == on && (!on || (row == _dropRow && column == _dropColumn))) return;
  if (_isOver) [self setNeedsDisplayInRect:[self dropCell]];
  _isOver     = on;
  _dropRow    = row;
  _dropColumn = column;
  if (_isOver) [self setNeedsDisplayInRect:[self dropCell]];
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)drag {
  return [self draggingUpdated:drag];
}
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)drag {
  int row = 0, column = 0;
  const BOOL isGood = _panel.importing.mayImport && [NTImport filesOf:drag] &&
                      [_panel placeOf:[self convertPoint:drag.draggingLocation fromView:nil]
                                  row:&row
                               column:&column];
  [self showDropAt:row column:column on:isGood];
  return isGood ? NSDragOperationCopy : NSDragOperationNone;
}
- (void)draggingExited:(id<NSDraggingInfo>)drag {
  [self showDropAt:0 column:0 on:NO];
}
- (void)draggingEnded:(id<NSDraggingInfo>)drag {
  [self showDropAt:0 column:0 on:NO];
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)drag {
  const BOOL isGood       = [self draggingUpdated:drag] != NSDragOperationNone;
  NSArray<NSURL *> *files = [NTImport filesOf:drag];
  const int row = _dropRow, column = _dropColumn;
  [self showDropAt:0 column:0 on:NO];
  if (!isGood || !files) return NO;
  _panel.timeline->setCurrentRow(row);
  _panel.timeline->setCurrentColumn(column);
  [_panel.importing importDropped:files];
  return YES;
}
- (void)viewDidChangeEffectiveAppearance {
  self.needsDisplay = YES;
}
- (void)mouseDown:(NSEvent *)event {
  [_panel followFrom:event onRuler:NO];
}
- (NSMenu *)menuForEvent:(NSEvent *)event {
  return [_panel menuAt:[self convertPoint:event.locationInWindow fromView:nil]];
}
- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  if (!self.trackingAreas.count)
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:NSZeroRect
                                   options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                           NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                     owner:self
                                  userInfo:nil]];
}
// (what can be dragged says so)
- (void)mouseMoved:(NSEvent *)event {
  [[_panel cursorFor:event] set];
}
- (void)mouseExited:(NSEvent *)event {
  [NSCursor.arrowCursor set];
}
@end

@interface NTTimelineRuler : NSControl
@property(nonatomic, weak) NTTimelinePanel *panel;
@end

@implementation NTTimelineRuler
- (BOOL)isFlipped {
  return YES;
}
- (void)magnifyWithEvent:(NSEvent *)event {
  [_panel zoomBy:1 + event.magnification at:event];
}
- (void)drawRect:(NSRect)dirty {
  if (_panel.timeline)
    ntDrawTimelineRuler(NSGraphicsContext.currentContext.CGContext, self.bounds,
                        NSMinX(_panel.seen), *_panel.timeline, _panel.places, lookOf(self),
                        _panel.onionLook, _panel.range);
}
- (void)viewDidChangeEffectiveAppearance {
  self.needsDisplay = YES;
}
- (void)mouseDown:(NSEvent *)event {
  [_panel followFrom:event onRuler:YES];
}
- (NSMenu *)menuForEvent:(NSEvent *)event {
  return [_panel rulerMenuFor:event];
}
- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  if (self.trackingAreas.count) return;
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                         NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
}
- (void)mouseMoved:(NSEvent *)event {
  [_panel pointAt:event];
}
- (void)mouseExited:(NSEvent *)event {
  [_panel pointAt:nil];
}
- (void)scrollWheel:(NSEvent *)event {
  [_panel scroll:event];
}
@end

// Over the cells, so that they need not be drawn again when it goes on
@interface NTPlayhead : NSView
@end

@implementation NTPlayhead
- (NSView *)hitTest:(NSPoint)point {
  return nil;
}
- (void)drawRect:(NSRect)dirty {
  NSColor *accent = NSColor.controlAccentColor;
  [[accent colorWithAlphaComponent:0.15] setFill];
  NSRectFillUsingOperation(self.bounds, NSCompositingOperationSourceOver);
  [accent setFill];
  NSRectFill(NSMakeRect(0, 0, 1.5, self.bounds.size.height));
}
@end

//------------------------------------------------------------------------------

// One layer: there are only as many of these as are seen
@interface NTLayerHeader : NSView
@property(nonatomic, weak) NTTimelinePanel *panel;
@property(nonatomic) int column;
@property(nonatomic) BOOL isCurrent, isSelected;
@property(nonatomic, readonly) NSButton *eye, *lock;
@property(nonatomic, readonly) NSTextField *name;
@end

@implementation NTLayerHeader

- (instancetype)initWithPanel:(NTTimelinePanel *)panel {
  if (!(self = [super initWithFrame:NSZeroRect])) return nil;
  _panel              = panel;
  _eye                = [self button:@"x_prev_eye" action:@selector(eyeClicked:)];
  _lock               = [self button:@"x_lock" action:@selector(lockClicked:)];
  _name               = [NSTextField labelWithString:@""];
  _name.font          = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  _name.lineBreakMode = NSLineBreakByTruncatingTail;
  [self addSubview:_name];
  return self;
}

- (NSButton *)button:(NSString *)icon action:(SEL)action {
  NSButton *button = [[NSButton alloc] initWithFrame:NSZeroRect];
  [button setButtonType:NSButtonTypeToggle];
  button.bordered              = NO;
  button.imagePosition         = NSImageOnly;
  button.image                 = ntTimelineIcon([icon stringByAppendingString:@"_off"]);
  button.alternateImage        = ntTimelineIcon([icon stringByAppendingString:@"_on"]);
  button.refusesFirstResponder = YES;  // the keys stay the canvas's
  button.target                = self;
  button.action                = action;
  [self addSubview:button];
  return button;
}

- (BOOL)isFlipped {
  return YES;
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  const CGFloat height = _name.fittingSize.height, y = std::round(0.5 * (size.height - kIcon));
  _eye.frame  = NSMakeRect(4, y, kIcon, kIcon);
  _lock.frame = NSMakeRect(4 + kIcon, y, kIcon, kIcon);
  _name.frame = NSMakeRect(8 + 2 * kIcon, std::round(0.5 * (size.height - height)),
                           std::max<CGFloat>(1, size.width - 12 - 2 * kIcon), height);
}

- (void)show:(const ShellTimelineLayer &)layer
            of:(int)column
     isCurrent:(BOOL)isCurrent
    isSelected:(BOOL)isSelected {
  typedef ShellTimelineLayer::Kind Kind;
  const bool isThere = layer.kind != Kind::Empty;
  NSString *place    = [NSString stringWithFormat:@"Column %d", column + 1];
  _column            = column;
  // (of these there is nothing to be seen on the canvas)
  _eye.hidden              = !isThere || layer.kind == Kind::Palette || layer.kind == Kind::Text;
  _lock.hidden             = !isThere;
  _eye.state               = layer.isVisible ? NSControlStateValueOn : NSControlStateValueOff;
  _lock.state              = layer.isLocked ? NSControlStateValueOn : NSControlStateValueOff;
  _eye.accessibilityLabel  = [place stringByAppendingString:@" Visible"];
  _eye.toolTip             = layer.isVisible ? @"Hide" : @"Show";
  _lock.accessibilityLabel = [place stringByAppendingString:@" Locked"];
  _lock.toolTip            = layer.isLocked ? @"Unlock" : @"Lock";
  NSString *name           = toNSString(layer.name);
  if (![_name.stringValue isEqualToString:name]) _name.stringValue = name;
  _name.toolTip   = name;
  _name.textColor = !isThere          ? NSColor.tertiaryLabelColor
                    : layer.isVisible ? NSColor.labelColor
                                      : NSColor.secondaryLabelColor;
  if (isCurrent != _isCurrent || isSelected != _isSelected) self.needsDisplay = YES;
  _isCurrent  = isCurrent;
  _isSelected = isSelected;
}

- (void)drawRect:(NSRect)dirty {
  const NSSize size = self.bounds.size;
  if (_isCurrent || _isSelected) {
    [[NSColor.controlAccentColor colorWithAlphaComponent:_isSelected ? 0.5 : 0.25] setFill];
    NSRectFillUsingOperation(self.bounds, NSCompositingOperationSourceOver);
  }
  [NSColor.separatorColor setFill];
  NSRectFillUsingOperation(NSMakeRect(0, size.height - 1, size.width, 1),
                           NSCompositingOperationSourceOver);
}

- (NSView *)hitTest:(NSPoint)point {
  NSView *view = [super hitTest:point];
  return view == _name ? self : view;
}
- (void)mouseDown:(NSEvent *)event {
  // (the second click on its name, not beside the eye and the lock)
  if (event.clickCount == 2 &&
      NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], _name.frame))
    [_panel renameLayer:_column];
  else
    [_panel followLayer:_column from:event];
}
- (NSMenu *)menuForEvent:(NSEvent *)event {
  return [_panel menuOfLayer:_column];
}
- (void)scrollWheel:(NSEvent *)event {
  [_panel scroll:event];
}

// (what they show is the timeline's to say)
- (void)eyeClicked:(NSButton *)button {
  [_panel endNames];
  if (_panel.timeline) _panel.timeline->setVisible(_column, button.state == NSControlStateValueOn);
  [_panel changed:ShellTimeline::Change::Cells];
}
- (void)lockClicked:(NSButton *)button {
  [_panel endNames];
  if (_panel.timeline) _panel.timeline->setLocked(_column, button.state == NSControlStateValueOn);
  [_panel changed:ShellTimeline::Change::Cells];
}

@end

@interface NTHeaders : NSView
@end
@implementation NTHeaders
- (BOOL)isFlipped {
  return YES;
}
@end

//------------------------------------------------------------------------------

@implementation NTTimelinePanel {
  NSScrollView *_scroll;
  NTTimelineCells *_cells;
  NTTimelineRuler *_ruler;
  NTPlayhead *_playhead;
  NTHeaders *_headers;
  NSMutableArray<NTLayerHeader *> *_rows;
  NSBox *_line;
  NSButton *_play, *_loop;
  NSTextField *_newName;  // over the one of the layer _renamed, or hidden
  int _renamed, _menuLayer;
  double _wide;       // a frame, as far as it was zoomed: before that is rounded
  int _row, _column;  // the current ones, as far as they were followed
  std::map<int, ShellTimelineLayer> _shownLayers;
  int _pointed;  // the frame whose mark the pointer is at, or -1
  BOOL _isPointedFixed;
  NTOnionOpacity *__weak _opacity;
  id _keys;  // who is told of the command key: the canvas has the focus
}

@synthesize places = _places;

- (instancetype)initWithFrame:(NSRect)frame {
  if (!(self = [super initWithFrame:frame])) return nil;
  _row = _column = _pointed = _renamed = _menuLayer = -1;
  _rows                                             = [NSMutableArray array];
  if (!Preferences::instance()->isOnionSkinEnabled()) _places.markHeight = 0;

  _cells                       = [[NTTimelineCells alloc] initWithFrame:NSZeroRect];
  _cells.panel                 = self;
  _cells.refusesFirstResponder = YES;
  _cells.accessibilityLabel    = @"Cells";
  [_cells registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
  _playhead                    = [[NTPlayhead alloc] initWithFrame:NSZeroRect];
  [_cells addSubview:_playhead];
  _ruler                       = [[NTTimelineRuler alloc] initWithFrame:NSZeroRect];
  _ruler.panel                 = self;
  _ruler.refusesFirstResponder = YES;
  _ruler.accessibilityLabel    = @"Frames";

  _scroll                                = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  _scroll.documentView                   = _cells;
  _scroll.hasHorizontalScroller          = YES;
  _scroll.hasVerticalScroller            = YES;
  _scroll.autohidesScrollers             = YES;
  _scroll.borderType                     = NSNoBorder;
  _scroll.drawsBackground                = NO;
  _scroll.horizontalScroller.controlSize = NSControlSizeSmall;
  _scroll.verticalScroller.controlSize   = NSControlSizeSmall;
  // (what is beside it has to keep up)
  _scroll.horizontalScrollElasticity                  = NSScrollElasticityNone;
  _scroll.verticalScrollElasticity                    = NSScrollElasticityNone;
  _scroll.contentView.postsBoundsChangedNotifications = YES;
  [NSNotificationCenter.defaultCenter addObserver:self
                                         selector:@selector(scrolled:)
                                             name:NSViewBoundsDidChangeNotification
                                           object:_scroll.contentView];

  _headers               = [[NTHeaders alloc] initWithFrame:NSZeroRect];
  _headers.clipsToBounds = YES;
  _newName                    = [NSTextField textFieldWithString:@""];
  _newName.controlSize        = NSControlSizeSmall;
  _newName.font               = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  _newName.cell.scrollable    = YES;
  _newName.delegate           = self;
  _newName.hidden             = YES;
  _newName.accessibilityLabel = @"Layer Name";
  [_newName sizeToFit];
  [_headers addSubview:_newName];
  _line                  = [[NSBox alloc] init];
  _line.boxType          = NSBoxSeparator;
  _play                  = [self button:@"play" action:@selector(playClicked:)];
  _loop                  = [self button:@"loop" action:@selector(loopClicked:)];
  _wide                  = _places.frameWidth;
  // (each step of it is as many times as wide)
  _zoom             = [NSSlider sliderWithValue:std::log2(_wide)
                                       minValue:std::log2(ShellTimelineLayout::nearestWidth(0))
                                       maxValue:std::log2(ShellTimelineLayout::nearestWidth(1e9))
                                         target:self
                                         action:@selector(zoomed:)];
  _zoom.controlSize = NSControlSizeMini;
  _zoom.refusesFirstResponder = YES;
  _zoom.accessibilityLabel    = @"Timeline Zoom";
  _zoom.toolTip               = @"Zoom in/out of timeline";
  for (NSView *view in @[ _headers, _ruler, _scroll, _line, _play, _loop ]) [self addSubview:view];
  NTTimelinePanel *__weak me = self;
  _keys                      = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged
                                                                     handler:^(NSEvent *event) {
                                                  [me keysChanged:event];
                                                  return event;
                                                                     }];
  [self place];
  return self;
}

- (void)dealloc {
  [NSEvent removeMonitor:_keys];
}

// While it is down that is what goes on, and to stop it is what it does
- (NSButton *)button:(NSString *)icon action:(SEL)action {
  NSButton *button = [[NSButton alloc] initWithFrame:NSZeroRect];
  [button setButtonType:NSButtonTypeToggle];
  button.bordered              = NO;
  button.imagePosition         = NSImageOnly;
  button.image                 = ntActionIcon(icon);
  button.alternateImage        = ntActionIcon(@"pause");
  button.refusesFirstResponder = YES;  // the keys stay the canvas's
  button.target                = self;
  button.action                = action;
  return button;
}

- (void)keysChanged:(NSEvent *)event {
  const BOOL isDown = (event.modifierFlags & NSEventModifierFlagCommand) != 0;
  if (isDown == _isCommandDown) return;
  _isCommandDown = isDown;
  if (_timeline && _timeline->selection().r0 > 0) _cells.needsDisplay = YES;
}

- (BOOL)isFlipped {
  return YES;
}

- (NSControl *)cells {
  return _cells;
}
- (NSControl *)ruler {
  return _ruler;
}
- (NSRect)seen {
  return _scroll.contentView.bounds;
}

- (CGFloat)rulerHeight {
  return kNTRulerHeight + _places.markHeight;
}

- (CGFloat)height {
  const CGFloat scroller = _scroll.scrollerStyle == NSScrollerStyleLegacy
                               ? [NSScroller scrollerWidthForControlSize:NSControlSizeSmall
                                                           scrollerStyle:NSScrollerStyleLegacy]
                               : 0;
  return self.rulerHeight + kLayers * _places.layerHeight + scroller;
}

- (CGFloat)headerWidth {
  return kHeaders;
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self place];
}

- (void)place {
  if (!_line) return;
  const CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
  const CGFloat left  = kHeaders + kLine;
  const CGFloat ruler = self.rulerHeight, cells = std::max<CGFloat>(1, width - left),
                below = std::max<CGFloat>(1, height - ruler);
  _line.frame         = NSMakeRect(kHeaders, 0, kLine, height);
  const CGFloat y     = std::round(0.5 * (ruler - kPlay));
  _play.frame         = NSMakeRect(4, y, kPlay, kPlay);
  _loop.frame         = NSMakeRect(4 + kPlay, y, kPlay, kPlay);
  _ruler.frame        = NSMakeRect(left, 0, cells, ruler);
  _scroll.frame       = NSMakeRect(left, ruler, cells, below);
  _headers.frame      = NSMakeRect(0, ruler, kHeaders, _scroll.contentView.frame.size.height);
  [self fit];
  [self showLayers];
}

// \p at: from the left of what is seen, what stays there
- (void)setFrameWidth:(double)width at:(CGFloat)at {
  _wide             = width;
  _zoom.doubleValue = std::log2(width);
  width             = ShellTimelineLayout::nearestWidth(width);
  if (width == _places.frameWidth) return;
  const NSRect seen  = self.seen;
  const CGFloat left = _places.leftAfter(width, NSMinX(seen), at);
  _places.frameWidth = width;
  [_opacity close];
  [self fit];
  [self scrollTo:NSMakePoint(left, NSMinY(self.seen))];
  _cells.needsDisplay = YES;
  _ruler.needsDisplay = YES;
}

- (double)frameWidth {
  return _places.frameWidth;
}

// The current frame stays where it is, if it is seen
- (void)setFrameWidth:(double)width {
  const NSRect seen = self.seen;
  const CGFloat now =
      _places.x(_timeline ? _timeline->currentRow() : 0) + 0.5 * _places.frameWidth - NSMinX(seen);
  const bool isSeen = 0 <= now && now <= seen.size.width;
  [self setFrameWidth:width at:isSeen ? now : 0.5 * seen.size.width];
}

- (void)zoomed:(id)sender {
  self.frameWidth = std::exp2(_zoom.doubleValue);
}

- (void)zoomBy:(double)factor at:(NSEvent *)event {
  const double least = ShellTimelineLayout::nearestWidth(0),
               most  = ShellTimelineLayout::nearestWidth(1e9);
  [self setFrameWidth:std::min(most, std::max(least, _wide * factor))
                   at:[_ruler convertPoint:event.locationInWindow fromView:nil].x];
}

//------------------------------------------------------------------------------
// What it shows

- (void)setTimeline:(ShellTimeline *)timeline {
  [self dropNames];
  _timeline = timeline;
  _row = _column = -1;
  [self fit];
  [self reveal];
  [self showAll];
}

- (void)changed:(ShellTimeline::Change)change {
  if (!_timeline) return;
  switch (change) {
  case ShellTimeline::Change::Cells:
    // (the layer may be another one now)
    [self dropNames];
    [self fit];
    [self showAll];
    break;
  case ShellTimeline::Change::Current: {
    const int row = _timeline->currentRow(), column = _timeline->currentColumn();
    // (that is also said when it is the same one)
    if (row == _row && column == _column) break;
    if (row != _row) [_opacity close];  // (its mark may have gone with it)
    [self fit];
    [self reveal];
    _ruler.needsDisplay = YES;
    self.needsLayout    = YES;
    break;
  }
  case ShellTimeline::Change::Selection:
    _cells.needsDisplay = YES;
    self.needsLayout    = YES;  // (the layers that are)
    break;
  }
}

- (void)setOnionSkin:(ShellOnionSkin *)skin {
  [_opacity close];
  _onionSkin = skin;
  [self onionSkinChanged];
}

- (void)onionSkinChanged {
  _ruler.needsDisplay = YES;
  [_opacity marksChanged];
}

- (NTOnionLook)onionLook {
  NTOnionLook look;
  if (!_onionSkin) return look;
  look.marks          = _onionSkin->marks();
  look.isOn           = _onionSkin->isOn();
  look.pointed        = _pointed;
  look.isPointedFixed = _isPointedFixed;
  return look;
}

- (void)setPlayer:(NTPlayer *)player {
  _player = player;
  [self playbackChanged];
}

- (void)playbackChanged {
  typedef ShellPlayback::How How;
  ShellPlayback *playback = _player.playback;
  const bool isPlaying    = _player.isPlaying;
  const auto show         = [&](NSButton *button, How how, NSString *name, NSString *key) {
    const bool isThis         = isPlaying && playback->how() == how;
    button.enabled            = playback != nullptr;
    button.state              = isThis ? NSControlStateValueOn : NSControlStateValueOff;
    button.accessibilityLabel = name;
    button.toolTip = isThis     ? [NSString stringWithFormat:@"Stop (%@)", key]
                     : playback ? [NSString stringWithFormat:@"%@ (%@), %g frames a second", name,
                                                             key, playback->rate()]
                                : name;
  };
  show(_play, How::Once, @"Play", @"P");
  show(_loop, How::Loop, @"Loop", @"L");
  _ruler.needsDisplay = YES;
}
- (void)playClicked:(id)sender {
  [_player play:ShellPlayback::How::Once];
  [self playbackChanged];
}
- (void)loopClicked:(id)sender {
  [_player play:ShellPlayback::How::Loop];
  [self playbackChanged];
}

- (ShellPlayback::Range)range {
  return _player.playback ? _player.playback->range() : ShellPlayback::Range();
}

- (NSPopover *)opacity {
  return _opacity;
}

- (void)showAll {
  _shownLayers.clear();
  _cells.needsDisplay = YES;
  _ruler.needsDisplay = YES;
  self.needsLayout    = YES;
}

// (Several things are told of one change, and to look at a layer takes the
// longer the more cells it has: once, before all is drawn)
- (void)layout {
  [super layout];
  [self showLayers];
}

// The room there is for the cells, and the line of the current frame. Another
// layer comes on top: what is seen stays where it is
- (void)fit {
  const int layers  = _places.layers;
  const NSSize seen = _scroll.contentView.bounds.size;
  if (_timeline)
    _places.fit(*_timeline, kLayers, int(seen.width / _places.frameWidth));
  else
    _places.frames = 1, _places.layers = kLayers;
  const NSSize size = NSMakeSize(std::max<CGFloat>(seen.width, _places.width()), _places.height());
  if (!NSEqualSizes(size, _cells.frame.size)) {
    NSPoint at = _scroll.contentView.bounds.origin;
    at.y += (_places.layers - layers) * _places.layerHeight;
    [_cells setFrameSize:size];
    [self scrollTo:at];
    _cells.needsDisplay = YES;
  }
  const int row   = _timeline ? _timeline->currentRow() : 0;
  _playhead.frame = NSMakeRect(_places.x(row), 0, _places.frameWidth, size.height);
}

- (void)scrollTo:(NSPoint)at {
  NSClipView *clip = _scroll.contentView;
  const NSSize all = _cells.frame.size, seen = clip.bounds.size;
  at.x = std::max<CGFloat>(0, std::min(at.x, all.width - seen.width));
  at.y = std::max<CGFloat>(0, std::min(at.y, all.height - seen.height));
  if (NSEqualPoints(at, clip.bounds.origin)) return;
  [clip scrollToPoint:at];
  [_scroll reflectScrolledClipView:clip];
}

- (void)revealRow:(int)row {
  const NSRect seen = self.seen;
  const CGFloat x   = _places.x(row);
  [self scrollTo:NSMakePoint(
                     std::min(std::max(NSMinX(seen), x + _places.frameWidth - seen.size.width), x),
                     NSMinY(seen))];
}

// No farther than it takes
- (void)revealRow:(int)row column:(int)column {
  const NSRect seen = self.seen;
  const CGFloat x = _places.x(row), y = _places.y(column);
  NSPoint at = seen.origin;
  at.x       = std::min(std::max(at.x, x + _places.frameWidth - seen.size.width), x);
  at.y       = std::min(std::max(at.y, y + _places.layerHeight - seen.size.height), y);
  [self scrollTo:at];
}

- (void)reveal {
  if (!_timeline) return;
  _row    = _timeline->currentRow();
  _column = _timeline->currentColumn();
  // (as it plays a page at a time, and not a frame at each)
  if (_player.isPlaying) {
    const NSRect seen = self.seen;
    const CGFloat x   = _places.x(_row);
    if (x < NSMinX(seen) || x + _places.frameWidth > NSMaxX(seen))
      [self scrollTo:NSMakePoint(x, NSMinY(seen))];
    return;
  }
  [self revealRow:_row column:std::max(0, _column)];
}

- (void)scrolled:(NSNotification *)note {
  _ruler.needsDisplay = YES;
  [self showLayers];
}

- (void)scroll:(NSEvent *)event {
  if (event.modifierFlags & NSEventModifierFlagCommand)
    [self zoomBy:std::exp2(event.scrollingDeltaY * (event.hasPreciseScrollingDeltas ? 0.01 : 0.2))
              at:event];
  else
    [_scroll scrollWheel:event];
}

- (ShellTimelineLayer)layerAt:(int)column {
  const auto known = _shownLayers.find(column);
  if (known != _shownLayers.end()) return known->second;
  return _shownLayers[column] = _timeline ? _timeline->layer(column) : ShellTimelineLayer();
}

- (void)showLayers {
  const NSRect seen = self.seen;
  if (!_timeline || seen.size.height < 1) return;
  const int above = std::min(_places.layers - 1, _places.columnAt(NSMinY(seen))),
            below = std::max(0, _places.columnAt(NSMaxY(seen) - 0.5));
  const int count = std::max(0, above - below + 1);
  while ((int)_rows.count < count) {
    NTLayerHeader *row = [[NTLayerHeader alloc] initWithPanel:self];
    [_rows addObject:row];
    [_headers addSubview:row positioned:NSWindowBelow relativeTo:_newName];
  }
  const int current            = _timeline->currentColumn();
  const std::set<int> selected = _layers ? _layers->selection() : std::set<int>();
  for (int i = 0; i < (int)_rows.count; ++i) {
    NTLayerHeader *row = _rows[i];
    row.hidden         = i >= count;
    if (row.hidden) continue;
    const int column = above - i;
    row.frame = NSMakeRect(0, _places.y(column) - NSMinY(seen), kHeaders, _places.layerHeight);
    [row show:[self layerAt:column]
                of:column
         isCurrent:column == current
        isSelected:selected.count(column) > 0];
  }
  if (_renamed < 0) return;
  const CGFloat height = _newName.frame.size.height, x = 5 + 2 * kIcon;
  _newName.frame = NSMakeRect(
      x, _places.y(_renamed) - NSMinY(seen) + std::round(0.5 * (_places.layerHeight - height)),
      kHeaders - x - 2, height);
}

- (NSView *)headerOf:(int)column {
  [self layoutSubtreeIfNeeded];
  for (NTLayerHeader *row in _rows)
    if (!row.hidden && row.column == column) return row;
  return nil;
}

//------------------------------------------------------------------------------
// The pointer

- (ShellTimelineLayout::Hold)holdOf:(NSPoint)p with:(NSEventModifierFlags)keys {
  return _places.holdAt(
      *_timeline, [self](int column) { return [self layerAt:column]; }, p.x, p.y,
      (keys & NSEventModifierFlagCommand) != 0);
}

- (NSCursor *)cursorFor:(NSEvent *)event {
  if (!_timeline) return NSCursor.arrowCursor;
  const auto hold = [self holdOf:[_cells convertPoint:event.locationInWindow fromView:nil]
                            with:event.modifierFlags];
  return hold.grip == ShellTimeline::Grip::Cell    ? NSCursor.arrowCursor
         : hold.grip == ShellTimeline::Grip::Block ? NSCursor.openHandCursor
                                                   : NSCursor.resizeLeftRightCursor;
}

// For the cells that are selected, or the one there, if it is none of them
- (NSMenu *)menuAt:(NSPoint)p {
  if (!_timeline) return nil;
  const auto hold = [self holdOf:p with:0];
  if (!_timeline->selection().contains(hold.row, hold.column)) {
    if (!_timeline->press(ShellTimeline::Grip::Cell, hold.row, hold.column)) return nil;
    _timeline->release();
  }
  return self.menu;
}

- (BOOL)placeOf:(NSPoint)p row:(int *)row column:(int *)column {
  if (!_timeline) return NO;
  *row    = _places.rowAt(p.x);
  *column = _places.columnAt(p.y);
  if (*row < 0 || *column < 0) return NO;
  // above the layers there is one new one, wherever that is
  *column = std::min(*column, _timeline->columnCount());
  return YES;
}

// Which frame, and where on the ruler
- (ShellTimelineLayout::OnRuler)onRuler:(NSEvent *)event row:(int *)row {
  *row = _places.rowAt([_cells convertPoint:event.locationInWindow fromView:nil].x);
  return _places.onRulerAt([_ruler convertPoint:event.locationInWindow fromView:nil].y);
}

// A click there would set or take away a mark: shown before it is done
- (void)pointAt:(NSEvent *)event {
  typedef ShellTimelineLayout::OnRuler OnRuler;
  int row          = -1;
  BOOL isFixed     = NO;
  NSString *advice = nil;
  if (event && _onionSkin && _timeline) {
    const OnRuler at = [self onRuler:event row:&row];
    isFixed          = at == OnRuler::Fixed;
    if (at == OnRuler::Numbers || at == OnRuler::Range || row < 0)
      row = -1;
    else if (row == _timeline->currentRow()) {
      advice = @"Double Click to Toggle Onion Skin";
      row    = -1;
    } else {
      advice = isFixed ? @"Fixed Onion Skin Toggle" : @"Relative Onion Skin Toggle";
      if (_onionSkin->hasMark(row, isFixed))
        advice = [advice stringByAppendingString:@"\nRight-click to adjust opacity"];
    }
  }
  if (_ruler.toolTip != advice && ![_ruler.toolTip isEqualToString:advice]) _ruler.toolTip = advice;
  if (row == _pointed && isFixed == _isPointedFixed) return;
  _pointed            = row;
  _isPointedFixed     = isFixed;
  _ruler.needsDisplay = YES;
}

// At a mark how much is seen of it, elsewhere the menu
- (NSMenu *)rulerMenuFor:(NSEvent *)event {
  typedef ShellTimelineLayout::OnRuler OnRuler;
  [_opacity close];
  if (!_onionSkin || !_timeline) return nil;
  int row;
  const OnRuler at = [self onRuler:event row:&row];
  _menuRow         = std::max(0, row);
  if ((at == OnRuler::Fixed || at == OnRuler::Moving) && row != _timeline->currentRow())
    for (const ShellOnionMark &mark : _onionSkin->marks())
      if (mark.row == row && mark.isFixed == (at == OnRuler::Fixed)) {
        NTOnionOpacity *opacity = [[NTOnionOpacity alloc] initWithSkin:_onionSkin mark:mark];
        _opacity                = opacity;
        const NSRect dot = NSMakeRect(_places.x(row) - NSMinX(self.seen), 0, _places.frameWidth,
                                      _places.markHeight);
        [opacity showRelativeToRect:dot ofView:_ruler preferredEdge:NSRectEdgeMinY];
        return nil;
      }
  return _rulerMenu;
}

// By its name, up and down. The others make room at once
- (void)followLayer:(int)column from:(NSEvent *)event {
  if (!_timeline || !_layers) return;
  [self endNames];
  ShellLayers::Keys keys;
  keys.shift   = (event.modifierFlags & NSEventModifierFlagShift) != 0;
  keys.command = (event.modifierFlags & NSEventModifierFlagCommand) != 0;
  if (!_layers->press(column, keys)) return;
  const NSEventMask moved = NSEventMaskLeftMouseDragged, up = NSEventMaskLeftMouseUp;
  [NSEvent startPeriodicEventsAfterDelay:0.1 withPeriod:0.05];
  NSPoint at = event.locationInWindow;
  for (;;) {
    NSEvent *next = [self.window nextEventMatchingMask:moved | up | NSEventMaskPeriodic];
    // the scene may have gone meanwhile
    if (!_layers || !next) break;
    if (next.type != NSEventTypePeriodic) at = next.locationInWindow;
    const CGFloat y = [_cells convertPoint:at fromView:nil].y;
    const int to    = std::min(std::max(0, _places.columnAt(y)), _timeline->columnCount() - 1);
    if (to != column && _layers->isDragging()) {
      column = to;
      _layers->drag(column);
      const NSRect seen = self.seen;
      const CGFloat top = _places.y(column);
      [self scrollTo:NSMakePoint(NSMinX(seen),
                                 std::min(std::max(NSMinY(seen),
                                                   top + _places.layerHeight - seen.size.height),
                                          top))];
    }
    if (next.type == NSEventTypeLeftMouseUp) break;
  }
  [NSEvent stopPeriodicEvents];
  if (_layers) _layers->release();
}

// For the ones that are selected, or this one, if it is none of them
- (NSMenu *)menuOfLayer:(int)column {
  if (!_layers) return nil;
  [self endNames];
  if (!_layers->selection().count(column)) {
    if (!_layers->press(column)) return nil;
    _layers->release();
  }
  _menuLayer = column;
  return _layerMenu;
}

//------------------------------------------------------------------------------
// The name of a layer, typed in where it is

- (void)renameLayer {
  [self renameLayer:_menuLayer];
}

- (void)renameLayer:(int)column {
  [self endNames];
  if (!_layers || !_layers->canRename(column)) return;
  _renamed             = column;
  _newName.stringValue = toNSString([self layerAt:column].name);
  _newName.hidden      = NO;
  [self showLayers];
  [self.window makeFirstResponder:_newName];
}

- (void)endNames {
  if (_renamed < 0) return;
  [self.window makeFirstResponder:nil];
  if (_typed) _typed();
}

- (void)dropNames {
  if (_renamed < 0) return;
  _renamed = -1;
  [_newName abortEditing];
  _newName.hidden = YES;
  if (_typed) _typed();
}

- (void)controlTextDidEndEditing:(NSNotification *)note {
  const int column = _renamed;
  if (column < 0) return;
  const std::wstring name = ::to_wstring(_newName.stringValue.UTF8String);
  const bool isNew        = name != [self layerAt:column].name;
  _renamed                = -1;
  _newName.hidden         = YES;
  if (isNew && _layers) _layers->rename(column, name);
  // (the window goes on with who is to have the keys after this)
  if ([note.userInfo[@"NSTextMovement"] integerValue] == NSTextMovementReturn && _typed) _typed();
}

- (BOOL)control:(NSControl *)control
               textView:(NSTextView *)textView
    doCommandBySelector:(SEL)command {
  if (command != @selector(cancelOperation:)) return NO;
  [self dropNames];
  return YES;
}

// With a loop of its own, as a slider. Of the places the pointer has been to
// only the last one counts; and while it is held beside what is seen, that is
// scrolled there
- (void)followFrom:(NSEvent *)event onRuler:(BOOL)isOnRuler {
  if (!_timeline) return;
  [self endNames];
  const auto rowAt = [&](NSEvent *e) {
    return std::max(
        0, self->_places.rowAt([self->_cells convertPoint:e.locationInWindow fromView:nil].x));
  };
  // (as far as the empty one on top: farther there is nothing to go to)
  const auto columnAt = [&](NSEvent *e) {
    const NSPoint p = [self->_cells convertPoint:e.locationInWindow fromView:nil];
    return std::min(std::max(0, self->_places.columnAt(p.y)), self->_places.layers - 1);
  };
  ShellTimeline::Grip grip = ShellTimeline::Grip::Cell;
  typedef ShellTimelineLayout::OnRuler OnRuler;
  bool isOnMarks = false, isOnRange = false;
  if (isOnRuler) {
    int row;
    const OnRuler at = [self onRuler:event row:&row];
    if (_onionSkin && (at == OnRuler::Fixed || at == OnRuler::Moving)) {
      if (row == _timeline->currentRow() && event.clickCount == 2)
        return _onionSkin->setOn(!_onionSkin->isOn());
      isOnMarks = _onionSkin->press(row, at == OnRuler::Fixed);
    }
    isOnRange = at == OnRuler::Range && !self.range.isEmpty() && _player.playback->press(row);
    if (!isOnMarks && !isOnRange) {
      // (to go somewhere is not to be taken along)
      [_player stop];
      _timeline->setCurrentRow(rowAt(event));
    }
    [self pointAt:nil];
  } else {
    [_player stop];
    ShellTimeline::Keys keys;
    keys.shift      = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    keys.command    = (event.modifierFlags & NSEventModifierFlagCommand) != 0;
    keys.option     = (event.modifierFlags & NSEventModifierFlagOption) != 0;
    const auto hold = [self holdOf:[_cells convertPoint:event.locationInWindow fromView:nil]
                              with:event.modifierFlags];
    grip            = hold.grip;
    if (!_timeline->press(grip, hold.row, hold.column, keys)) return;
    if (grip == ShellTimeline::Grip::Block) [NSCursor.closedHandCursor set];
  }
  const NSEventMask moved = NSEventMaskLeftMouseDragged, up = NSEventMaskLeftMouseUp;
  [NSEvent startPeriodicEventsAfterDelay:0.1 withPeriod:0.05];
  NSEvent *last = event;
  int row = rowAt(event), column = columnAt(event);
  for (;;) {
    NSEvent *next = [self.window nextEventMatchingMask:moved | up | NSEventMaskPeriodic];
    while (next.type != NSEventTypeLeftMouseUp)
      if (NSEvent *later = [self.window nextEventMatchingMask:moved | up | NSEventMaskPeriodic
                                                    untilDate:NSDate.distantPast
                                                       inMode:NSEventTrackingRunLoopMode
                                                      dequeue:YES])
        last = next.type == NSEventTypeLeftMouseDragged ? next : last, next = later;
      else
        break;
    // the scene may have gone meanwhile
    if (!_timeline || !next) break;
    if (next.type != NSEventTypePeriodic) last = next;
    const int newRow = rowAt(last), newColumn = columnAt(last);
    if (newRow != row || newColumn != column) {
      row = newRow, column = newColumn;
      if (isOnMarks) {
        if (_onionSkin) _onionSkin->drag(row);
        [self revealRow:row];
      } else if (isOnRange) {
        if (_player.playback) _player.playback->drag(row);
        [self revealRow:row];
      } else if (isOnRuler)
        _timeline->setCurrentRow(row);
      else {
        _timeline->drag(row, std::min(column, _timeline->columnCount()));
        [self fit];
        [self revealRow:row column:column];
        // (where a block is to go is not told when it cannot)
        if (grip == ShellTimeline::Grip::Block) _cells.needsDisplay = YES;
      }
    }
    if (next.type == NSEventTypeLeftMouseUp) break;
  }
  [NSEvent stopPeriodicEvents];
  if (isOnMarks && _onionSkin) _onionSkin->release();
  if (isOnRange && _player.playback) _player.playback->release();
  if (isOnRuler || !_timeline) return;
  _timeline->release();
  if (grip == ShellTimeline::Grip::Cell) return;
  _cells.needsDisplay = YES;
  [[self cursorFor:last] set];
}

@end
