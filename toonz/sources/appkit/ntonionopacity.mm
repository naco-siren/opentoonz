#import "ntonionopacity.h"

#include <algorithm>
#include <cmath>

@implementation NTOnionOpacity {
  ShellOnionSkin *_skin;
  ShellOnionMark _mark;
  NSSlider *_slider;
  NSTextField *_number;
  NSButton *_auto;
}

- (instancetype)initWithSkin:(ShellOnionSkin *)skin mark:(const ShellOnionMark &)mark {
  if (!(self = [super init])) return nil;
  _skin = skin;
  _mark = mark;

  _slider                    = [NSSlider sliderWithValue:100
                                                minValue:1
                                                maxValue:100
                                                  target:self
                                                  action:@selector(slid:)];
  _slider.accessibilityLabel = @"Opacity";
  _number                    = [NSTextField textFieldWithString:@"100"];
  _number.alignment          = NSTextAlignmentRight;
  _number.accessibilityLabel = @"Opacity Value";
  _number.target             = self;
  _number.action             = @selector(typed:);
  _auto = [NSButton checkboxWithTitle:@"Auto" target:self action:@selector(autoClicked:)];
  NSStackView *row                              = [NSStackView stackViewWithViews:@[
    [NSTextField labelWithString:@"Opacity:"], _slider, _number, [NSTextField labelWithString:@"%"],
    _auto
  ]];
  row.spacing                                   = 6;
  row.translatesAutoresizingMaskIntoConstraints = NO;
  NSView *around                                = [[NSView alloc] initWithFrame:NSZeroRect];
  [around addSubview:row];
  [NSLayoutConstraint activateConstraints:@[
    [row.leadingAnchor constraintEqualToAnchor:around.leadingAnchor constant:12],
    [row.trailingAnchor constraintEqualToAnchor:around.trailingAnchor constant:-12],
    [row.topAnchor constraintEqualToAnchor:around.topAnchor constant:10],
    [row.bottomAnchor constraintEqualToAnchor:around.bottomAnchor constant:-10],
  ]];
  [_slider.widthAnchor constraintEqualToConstant:120].active = YES;
  [_number.widthAnchor constraintEqualToConstant:40].active  = YES;

  NSViewController *controller = [[NSViewController alloc] init];
  controller.view              = around;
  self.contentViewController   = controller;
  self.behavior                = NSPopoverBehaviorTransient;
  self.delegate                = self;
  [self marksChanged];
  return self;
}

- (void)marksChanged {
  if (!_skin) return;
  for (const ShellOnionMark &mark : _skin->marks())
    if (mark.row == _mark.row && mark.isFixed == _mark.isFixed) {
      _mark                = mark;
      const int percent    = std::min(100, std::max(1, int(std::lround(100 * mark.opacity))));
      _slider.integerValue = percent;
      _number.integerValue = percent;
      _auto.state          = mark.isAutomatic ? NSControlStateValueOn : NSControlStateValueOff;
      return;
    }
  [self close];
}

// (whoever changes the marks tells this too, by marksChanged)
- (void)slid:(id)sender {
  if (_skin) _skin->setOpacity(_mark, _slider.integerValue / 100.);
}
- (void)typed:(id)sender {
  const NSInteger percent = std::min<NSInteger>(100, std::max<NSInteger>(1, _number.integerValue));
  // (also said when the field is left as it was)
  if (_skin && percent != _slider.integerValue) _skin->setOpacity(_mark, percent / 100.);
  [self marksChanged];
}
- (void)autoClicked:(id)sender {
  if (!_skin) return;
  if (_auto.state == NSControlStateValueOn)
    _skin->setAutomatic(_mark);
  else
    _skin->setOpacity(_mark, _slider.integerValue / 100.);
}

- (void)popoverWillClose:(NSNotification *)note {
  _skin = nullptr;
}

@end
