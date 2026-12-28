#import "ntoptionsbar.h"

#import "ntstrings.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {
const CGFloat kArrow  = 22;
const CGFloat kSlider = 90, kNumber = 52, kText = 80, kGap = 5, kBetween = 16;

NSString *shown(const ShellToolOption &option, double number) {
  return option.isWhole ? [NSString stringWithFormat:@"%.0f", number]
                        : [NSString stringWithFormat:@"%.2f", number];
}
}  // namespace

// Says when it has been let go of
@interface NTSlider : NSSlider
@property(nonatomic) BOOL isDragging;
@end

@implementation NTSlider
- (void)mouseDown:(NSEvent *)event {
  _isDragging = YES;
  [super mouseDown:event];  // until the button is up
  _isDragging = NO;
  [self sendAction:self.action to:self.target];
}
@end

@interface NTOptionsRow : NSView
@end
@implementation NTOptionsRow
- (BOOL)isFlipped {
  return YES;
}
@end

// (A scroller would cover the lower half of the controls, where the system
// shows them always, as it does with a mouse)
@interface NTOptionsScroll : NSScrollView
- (void)scrollBy:(CGFloat)points;
@end
@implementation NTOptionsScroll
- (void)scrollBy:(CGFloat)points {
  const CGFloat most =
      std::max<CGFloat>(0, self.documentView.frame.size.width - self.contentSize.width);
  const CGFloat x = self.contentView.bounds.origin.x + points;
  [self.contentView scrollToPoint:NSMakePoint(std::min(std::max<CGFloat>(0, x), most), 0)];
}
// A wheel has one direction, and this has one
- (void)scrollWheel:(NSEvent *)event {
  if (event.hasPreciseScrollingDeltas || event.scrollingDeltaX != 0 || event.scrollingDeltaY == 0)
    [super scrollWheel:event];
  else
    [self scrollBy:-40 * event.scrollingDeltaY];
}
@end

namespace {
struct Controls {
  std::string id;
  NSButton *box       = nil;
  NSPopUpButton *list = nil;
  NSTextField *text   = nil;  // which is no number
  // of a pair the second too
  NTSlider *sliders[2]    = {nil, nil};
  NSTextField *numbers[2] = {nil, nil};
};
}  // namespace

@interface NTOptionsBar () <NSTextFieldDelegate>
@end

@implementation NTOptionsBar {
  NTOptionsScroll *_scroll;
  NTOptionsRow *_row;
  NSButton *_back, *_on;  // when there is more than fits
  std::vector<Controls> _controls;
  int _busy;  // with what one of the controls did
  BOOL _isToMake, _isMaking;
}

- (instancetype)initWithFrame:(NSRect)frame {
  if (!(self = [super initWithFrame:frame])) return nil;
  _row                             = [[NTOptionsRow alloc] init];
  _scroll                          = [[NTOptionsScroll alloc] init];
  _scroll.documentView             = _row;
  _scroll.drawsBackground          = NO;
  _scroll.hasHorizontalScroller    = NO;
  _scroll.hasVerticalScroller      = NO;
  _scroll.verticalScrollElasticity = NSScrollElasticityNone;
  [self addSubview:_scroll];
  _back = [self arrow:@"‹" title:@"Previous Options" action:@selector(goBack:)];
  _on   = [self arrow:@"›" title:@"More Options" action:@selector(goOn:)];
  _scroll.contentView.postsBoundsChangedNotifications = YES;
  [NSNotificationCenter.defaultCenter addObserver:self
                                         selector:@selector(showArrows)
                                             name:NSViewBoundsDidChangeNotification
                                           object:_scroll.contentView];
  [self place];
  return self;
}

- (NSButton *)arrow:(NSString *)arrow title:(NSString *)title action:(SEL)action {
  NSButton *button             = [NSButton buttonWithTitle:arrow target:self action:action];
  button.bordered              = NO;
  button.font                  = [NSFont systemFontOfSize:20];
  button.toolTip               = title;
  button.accessibilityLabel    = title;
  button.refusesFirstResponder = YES;
  [self addSubview:button];
  return button;
}

- (void)goBack:(id)sender {
  [_scroll scrollBy:-0.8 * _scroll.contentSize.width];
}
- (void)goOn:(id)sender {
  [_scroll scrollBy:0.8 * _scroll.contentSize.width];
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self place];
}

- (void)place {
  const NSSize size   = self.bounds.size;
  const CGFloat width = _row.frame.size.width;
  const BOOL isMore   = width > size.width;
  const CGFloat fits  = std::max<CGFloat>(1, isMore ? size.width - 2 * kArrow : size.width);
  _scroll.frame       = NSMakeRect(0, 0, fits, size.height);
  [_row setFrameSize:NSMakeSize(width, size.height)];
  _back.hidden = _on.hidden = !isMore;
  _back.frame               = NSMakeRect(fits, 0, kArrow, size.height);
  _on.frame                 = NSMakeRect(fits + kArrow, 0, kArrow, size.height);
  [_scroll scrollBy:0];  // not beyond the end
  [self showArrows];
}

- (void)showArrows {
  const CGFloat x = _scroll.contentView.bounds.origin.x;
  _back.enabled   = x > 0.5;
  _on.enabled     = x + _scroll.contentSize.width < _row.frame.size.width - 0.5;
}

//------------------------------------------------------------------------------
// The controls

- (void)setOptions:(ShellToolOptions *)options {
  _options = options;
  [self make];
}

- (void)changed:(ShellToolOptions::Change)change {
  if (change == ShellToolOptions::Change::Values && !_isToMake) return [self showValues];
  // the one that did it is still needed
  if (_busy)
    _isToMake = YES;
  else
    [self make];
}

- (CGFloat)add:(NSView *)view at:(CGFloat)x {
  const NSSize size = view.frame.size;
  view.frame = NSMakeRect(x, std::round(0.5 * (self.bounds.size.height - size.height)), size.width,
                          size.height);
  [_row addSubview:view];
  return x + size.width;
}

- (NSTextField *)fieldAs:(NSString *)name width:(CGFloat)width {
  NSTextField *field       = [NSTextField textFieldWithString:@""];
  field.controlSize        = NSControlSizeSmall;
  field.font               = [NSFont monospacedDigitSystemFontOfSize:NSFont.smallSystemFontSize
                                                              weight:NSFontWeightRegular];
  field.cell.scrollable    = YES;
  field.delegate           = self;
  field.accessibilityLabel = name;
  [field sizeToFit];
  [field setFrameSize:NSMakeSize(width, field.frame.size.height)];
  return field;
}

- (void)make {
  _isMaking         = YES;
  _isToMake         = NO;
  NSResponder *was  = self.window.firstResponder;
  const BOOL isOurs = [was isKindOfClass:NSView.class] && [(NSView *)was isDescendantOf:_row];
  for (NSView *view in _row.subviews.copy) [view removeFromSuperview];
  _controls.clear();
  _controls.reserve(_options ? _options->options().size() : 0);

  NSFont *font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  CGFloat x    = 10;
  if (_options)
    for (const ShellToolOption &option : _options->options()) {
      Controls c;
      c.id            = option.id;
      NSString *label = toNSString(option.label);
      NSString *name  = label.length ? label : toNSString(option.id);
      if (option.kind == ShellToolOption::Toggle) {
        c.box = [NSButton checkboxWithTitle:label target:self action:@selector(boxTicked:)];
        c.box.controlSize           = NSControlSizeSmall;
        c.box.font                  = font;
        c.box.refusesFirstResponder = YES;
        c.box.accessibilityLabel    = name;
        [c.box sizeToFit];
        x = [self add:c.box at:x];
      } else {
        if (label.length) {
          NSTextField *text = [NSTextField labelWithString:label];
          text.font         = font;
          [text sizeToFit];
          x = [self add:text at:x] + kGap;
        }
        if (option.kind == ShellToolOption::Number)
          for (int i = 0; i < (option.isPair ? 2 : 1); ++i) {
            NSString *which =
                option.isPair ? [name stringByAppendingString:i ? @" Max" : @" Min"] : name;
            NTSlider *slider             = [[NTSlider alloc] init];
            slider.controlSize           = NSControlSizeSmall;
            slider.minValue              = 0;
            slider.maxValue              = 1;
            slider.continuous            = YES;
            slider.refusesFirstResponder = YES;
            slider.target                = self;
            slider.action                = @selector(slid:);
            slider.accessibilityLabel    = which;
            [slider sizeToFit];
            [slider setFrameSize:NSMakeSize(kSlider, slider.frame.size.height)];
            c.sliders[i] = slider;
            c.numbers[i] = [self fieldAs:which width:kNumber];
            x            = [self add:slider at:x] + kGap;
            x            = [self add:c.numbers[i] at:x] + (option.isPair && !i ? 2 * kGap : 0);
          }
        else if (option.kind == ShellToolOption::Choice) {
          c.list                       = [[NSPopUpButton alloc] init];
          c.list.controlSize           = NSControlSizeSmall;
          c.list.font                  = font;
          c.list.refusesFirstResponder = YES;
          c.list.accessibilityLabel    = name;
          // (addItemWithTitle: would take one of the same title away)
          for (const std::wstring &choice : option.choices)
            [c.list.menu addItemWithTitle:toNSString(choice) action:nil keyEquivalent:@""];
          c.list.target = self;
          c.list.action = @selector(chosen:);
          [c.list sizeToFit];
          x = [self add:c.list at:x];
        } else {
          c.text = [self fieldAs:name width:kText];
          x      = [self add:c.text at:x];
        }
      }
      _controls.push_back(c);
      x += kBetween;
    }
  [_row setFrameSize:NSMakeSize(x, self.bounds.size.height)];
  [_scroll.contentView scrollToPoint:NSZeroPoint];
  [self place];
  _isMaking = NO;
  [self showValues];
  if (isOurs && _typed) _typed();
}

- (void)set:(NSTextField *)field to:(NSString *)text {
  // not while something is being typed in
  if (!field.currentEditor && ![field.stringValue isEqualToString:text]) field.stringValue = text;
}

- (void)showValues {
  if (!_options || _options->options().size() != _controls.size()) return;
  for (size_t k = 0; k < _controls.size(); ++k) {
    const Controls &c             = _controls[k];
    const ShellToolOption &option = _options->options()[k];
    if (c.box) c.box.state = option.value ? NSControlStateValueOn : NSControlStateValueOff;
    if (c.list) [c.list selectItemAtIndex:(NSInteger)option.value];
    if (c.text) [self set:c.text to:toNSString(option.text)];
    for (int i = 0; i < 2; ++i) {
      const double number = i ? option.second : option.value;
      if (c.sliders[i] && !c.sliders[i].isDragging)
        c.sliders[i].doubleValue = option.placeOf(number);
      if (c.numbers[i]) [self set:c.numbers[i] to:shown(option, number)];
    }
  }
}

//------------------------------------------------------------------------------
// What the user does with them

// \p what is done with the option the control is of, and which of a pair's
- (void)with:(NSView *)view do:(void (^)(const ShellToolOption &option, int which))what {
  if (!_options || _isMaking) return;
  for (const Controls &c : _controls) {
    int which = -1;
    if (view == c.box || view == c.list || view == c.text) which = 0;
    for (int i = 0; i < 2; ++i)
      if (view == c.sliders[i] || view == c.numbers[i]) which = i;
    if (which < 0) continue;
    const ShellToolOption *found = _options->find(c.id);
    if (!found) return;
    const ShellToolOption option = *found;  // the table may be made anew
    ++_busy;
    what(option, which);
    if (--_busy == 0) {
      if (_isToMake)
        [self make];
      else
        [self showValues];  // what it became, or still is
    }
    return;
  }
}

- (void)boxTicked:(NSButton *)box {
  ShellToolOptions *options = _options;
  [self with:box
          do:^(const ShellToolOption &option, int) {
            options->setOn(option.id, box.state == NSControlStateValueOn);
          }];
}

- (void)chosen:(NSPopUpButton *)list {
  ShellToolOptions *options = _options;
  [self with:list
          do:^(const ShellToolOption &option, int) {
            options->choose(option.id, (int)list.indexOfSelectedItem);
          }];
}

- (void)slid:(NTSlider *)slider {
  ShellToolOptions *options = _options;
  [self with:slider
          do:^(const ShellToolOption &option, int which) {
            options->setNumber(option.id, option.numberAt(slider.doubleValue), which == 1,
                               slider.isDragging);
          }];
}

- (void)controlTextDidEndEditing:(NSNotification *)note {
  NSTextField *field        = note.object;
  ShellToolOptions *options = _options;
  NSString *text            = field.stringValue;
  [self with:field
          do:^(const ShellToolOption &option, int which) {
            if (option.kind != ShellToolOption::Number) {
              if (toNSString(option.text) != nil && ![toNSString(option.text) isEqualToString:text])
                options->setText(option.id, ::to_wstring(text.UTF8String));
              return;
            }
            // what was there is only what is shown of the number
            if ([text isEqualToString:shown(option, which ? option.second : option.value)]) return;
            NSScanner *scanner = [NSScanner
                scannerWithString:[text stringByReplacingOccurrencesOfString:@"," withString:@"."]];
            double number;
            if ([scanner scanDouble:&number]) options->setNumber(option.id, number, which == 1);
          }];
  // (it does not take another text before this is over)
  NTOptionsBar *__weak me = self;
  dispatch_async(dispatch_get_main_queue(), ^{
    [me showValues];
  });
  const NSInteger how = [note.userInfo[@"NSTextMovement"] integerValue];
  if (how == NSTextMovementReturn && _typed) _typed();
}

- (BOOL)control:(NSControl *)control
               textView:(NSTextView *)editor
    doCommandBySelector:(SEL)command {
  if (command != @selector(cancelOperation:)) return NO;
  [control abortEditing];
  [self showValues];
  if (_typed) _typed();
  return YES;
}

@end
