#import "ntmainview.h"

#import "nttimelinepanel.h"
#import "nttoolbox.h"

#include <algorithm>

namespace {
const CGFloat kOptions = 34, kStatus = 24, kLine = 1, kPalette = 230;
}

@implementation NTMainView {
  NSView *_options, *_canvas, *_palette, *_status;
  NTToolBox *_tools;
  NTTimelinePanel *_timeline;
  NSBox *_below, *_beside, *_before, *_above;  // lines
}

- (instancetype)initWithFrame:(NSRect)frame
                      options:(NSView *)options
                        tools:(NTToolBox *)tools
                       canvas:(NSView *)canvas
                     timeline:(NTTimelinePanel *)timeline
                      palette:(NSView *)palette
                       status:(NSView *)status {
  if (!(self = [super initWithFrame:frame])) return nil;
  _options = options, _tools = tools, _canvas = canvas, _palette = palette, _status = status;
  _timeline = timeline;
  _above    = [[NSBox alloc] init];
  _below = [[NSBox alloc] init], _beside = [[NSBox alloc] init], _before = [[NSBox alloc] init];
  _below.boxType = _beside.boxType = _before.boxType = _above.boxType = NSBoxSeparator;
  for (NSView *view in @[
         _options, _tools, _palette, _status, _timeline, _timeline.zoom, _below, _beside, _before,
         _above, _canvas
       ])
    [self addSubview:view];
  // (a mouse is connected: the scrollers take room from now on)
  [NSNotificationCenter.defaultCenter addObserver:self
                                         selector:@selector(scrollersChanged:)
                                             name:NSPreferredScrollerStyleDidChangeNotification
                                           object:nil];
  [self place];
  return self;
}

- (BOOL)isFlipped {
  return YES;
}

- (void)scrollersChanged:(NSNotification *)note {
  dispatch_async(dispatch_get_main_queue(), ^{
    [self place];
  });
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self place];
}

// (At once and not in -layout, or the canvas would follow the edge of the
// window a frame late)
- (void)place {
  if (!_canvas) return;
  const CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
  const CGFloat top    = kOptions + kLine;
  const CGFloat middle = std::max<CGFloat>(1, height - top - kStatus);
  const CGFloat tools  = [_tools widthForHeight:middle];
  const CGFloat left   = tools + kLine;
  _options.frame       = NSMakeRect(0, 0, width, kOptions);
  _below.frame         = NSMakeRect(0, kOptions, width, kLine);
  _tools.frame         = NSMakeRect(0, top, tools, middle);
  _beside.frame        = NSMakeRect(tools, top, kLine, middle);
  const CGFloat canvas = std::max<CGFloat>(1, width - left - kLine - kPalette);
  const CGFloat timeline = _timeline.height;
  const CGFloat above    = std::max<CGFloat>(1, middle - timeline - kLine);
  _canvas.frame          = NSMakeRect(left, top, canvas, above);
  _above.frame           = NSMakeRect(left, top + above, canvas, kLine);
  _timeline.frame        = NSMakeRect(left, top + above + kLine, canvas, timeline);
  _before.frame        = NSMakeRect(left + canvas, top, kLine, middle);
  _palette.frame       = NSMakeRect(left + canvas + kLine, top, kPalette, middle);
  const CGFloat header = _timeline.headerWidth, foot = height - kStatus + 4;
  _timeline.zoom.frame = NSMakeRect(left + 8, foot, header - 16, kStatus - 8);
  _status.frame = NSMakeRect(left + header, foot, std::max<CGFloat>(1, width - left - header - 10),
                             kStatus - 8);
}

@end
