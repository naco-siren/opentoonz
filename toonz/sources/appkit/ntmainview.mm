#import "ntmainview.h"

#import "nttoolbox.h"

#include <algorithm>

namespace {
const CGFloat kOptions = 34, kStatus = 24, kLine = 1;
}

@implementation NTMainView {
  NSView *_options, *_canvas, *_status;
  NTToolBox *_tools;
  NSBox *_below, *_beside;  // lines
}

- (instancetype)initWithFrame:(NSRect)frame
                      options:(NSView *)options
                        tools:(NTToolBox *)tools
                       canvas:(NSView *)canvas
                       status:(NSView *)status {
  if (!(self = [super initWithFrame:frame])) return nil;
  _options = options, _tools = tools, _canvas = canvas, _status = status;
  _below = [[NSBox alloc] init], _beside = [[NSBox alloc] init];
  _below.boxType = _beside.boxType = NSBoxSeparator;
  for (NSView *view in @[ _options, _tools, _status, _below, _beside, _canvas ])
    [self addSubview:view];
  [self place];
  return self;
}

- (BOOL)isFlipped {
  return YES;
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
  _canvas.frame        = NSMakeRect(left, top, std::max<CGFloat>(1, width - left), middle);
  _status.frame        = NSMakeRect(10, height - kStatus + 4, width - 20, kStatus - 8);
}

@end
