#import "nttoolbox.h"

#import "nticons.h"
#import "nttools.h"

namespace {
const CGFloat kButton = 28, kMargin = 4, kGap = 7;  // between groups
}

@implementation NTToolBox {
  void (^_use)(int tool);
  NSMutableArray<NSButton *> *_buttons;
}

- (instancetype)initWithUse:(void (^)(int))use {
  if (!(self = [super initWithFrame:NSZeroRect])) return nil;
  _use     = use;
  _buttons = [NSMutableArray array];
  for (const NTTool &tool : ntTools()) {
    NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, kButton, kButton)];
    [button setButtonType:NSButtonTypePushOnPushOff];
    button.bezelStyle                      = NSBezelStyleRecessed;
    button.showsBorderOnlyWhileMouseInside = YES;
    if (NSImage *icon = ntToolIcon(tool.icon)) {
      button.image         = icon;
      button.imagePosition = NSImageOnly;
    } else  // better than nothing to click on
      button.title = [tool.title substringToIndex:1];
    NSString *key             = tool.key.length == 0 ? @""
                                : [tool.key isEqualToString:tool.key.lowercaseString]
                                    ? [NSString stringWithFormat:@" (%@)", tool.key.uppercaseString]
                                    : [NSString stringWithFormat:@" (⇧%@)", tool.key];
    button.toolTip            = [tool.title stringByAppendingString:key];
    button.accessibilityLabel = tool.title;
    button.refusesFirstResponder = YES;  // the keys stay the canvas's
    button.target                = self;
    button.action                = @selector(pushed:);
    button.tag                   = &tool - ntTools().data();
    [_buttons addObject:button];
    [self addSubview:button];
  }
  return self;
}

- (BOOL)isFlipped {
  return YES;
}

// Where they go in that height; the width it takes
- (CGFloat)placeIn:(CGFloat)height move:(BOOL)isToMove {
  CGFloat x = kMargin, y = kMargin;
  for (NSButton *button in _buttons) {
    if (ntTools()[button.tag].isFirst && y > kMargin) y += kGap;
    if (y > kMargin && y + kButton + kMargin > height) x += kButton, y = kMargin;
    if (isToMove) button.frame = NSMakeRect(x, y, kButton, kButton);
    y += kButton;
  }
  return x + kButton + kMargin;
}

- (CGFloat)widthForHeight:(CGFloat)height {
  return [self placeIn:height move:NO];
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self placeIn:size.height move:YES];
}

- (void)pushed:(NSButton *)button {
  // (which one is on is not the button's to say)
  button.state =
      button.state == NSControlStateValueOn ? NSControlStateValueOff : NSControlStateValueOn;
  _use((int)button.tag);
}

- (void)setTool:(const std::string &)name {
  for (NSButton *button in _buttons)
    button.state =
        name == ntTools()[button.tag].name ? NSControlStateValueOn : NSControlStateValueOff;
}

@end
