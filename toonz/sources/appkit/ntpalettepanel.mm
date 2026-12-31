#import "ntpalettepanel.h"

#import "ntcolorwheel.h"
#import "ntpicture.h"
#import "ntslider.h"
#import "ntstrings.h"

#include <algorithm>

namespace {
const CGFloat kMargin = 8, kGap = 6, kRow = 22, kLine = 20, kWheel = 128, kButton = 24;

const struct {
  ShellPalette::Channel channel;
  NSString *label, *name;
} kChannels[]           = {{ShellPalette::Red, @"R", @"Red"},
                           {ShellPalette::Green, @"G", @"Green"},
                           {ShellPalette::Blue, @"B", @"Blue"},
                           {ShellPalette::Matte, @"A", @"Alpha"}};
const int kChannelCount = 4;

NSTextField *label(NSString *text) {
  NSTextField *field = [NSTextField labelWithString:text];
  field.font         = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  return field;
}
}  // namespace

// What a style looks like
@interface NTChip : NSView
@property(nonatomic) ShellPalette *palette;
@property(nonatomic) int style;
@property(nonatomic) TPixel32 color;
@property(nonatomic) BOOL isPlain;
@end

@implementation NTChip
- (void)drawRect:(NSRect)dirty {
  const NSRect all = self.bounds;
  if (_isPlain) {
    // PageViewer::paintEvent(): the colour, and at the bottom as opaque as it is
    TPixel32 opaque = _color;
    opaque.m        = 255;
    [ntColor(opaque, self.window) setFill];
    NSRectFill(all);
    if (_color.m != 255) {
      const NSRect below = NSMakeRect(0, 0, all.size.width, std::round(0.4 * all.size.height));
      const CGFloat side = 0.5 * below.size.height;
      for (int i = 0; i * side < below.size.width; ++i)
        for (int k = 0; k < 2; ++k) {
          [(i + k) % 2 ? NSColor.whiteColor : [NSColor colorWithWhite:0.75 alpha:1] setFill];
          NSRectFill(NSIntersectionRect(below, NSMakeRect(i * side, k * side, side, side)));
        }
      [ntColor(_color, self.window) setFill];
      NSRectFillUsingOperation(below, NSCompositingOperationSourceOver);
    }
  } else if (_palette) {
    const NSSize pixels = [self convertSizeToBacking:all.size];
    [NSColor.whiteColor setFill];
    NSRectFill(all);
    [ntPicture(_palette->icon(_style, TDimension((int)pixels.width, (int)pixels.height)), all.size,
               self.window) drawInRect:all];
  }
  [[NSColor.labelColor colorWithAlphaComponent:0.4] setStroke];
  [NSBezierPath strokeRect:NSInsetRect(all, 0.5, 0.5)];
}
@end

@interface NTStyleCell : NSTableCellView
@property(nonatomic) NTChip *chip;
@property(nonatomic) NSTextField *number;
@end

@implementation NTStyleCell
- (instancetype)initWithFrame:(NSRect)frame {
  if (!(self = [super initWithFrame:frame])) return nil;
  _chip                = [[NTChip alloc] init];
  _number              = label(@"");
  _number.font         = [NSFont monospacedDigitSystemFontOfSize:NSFont.smallSystemFontSize
                                                          weight:NSFontWeightRegular];
  _number.textColor    = NSColor.secondaryLabelColor;
  _number.alignment    = NSTextAlignmentRight;
  NSTextField *name    = label(@"");
  name.lineBreakMode   = NSLineBreakByTruncatingTail;
  name.cell.scrollable = YES;
  self.textField       = name;
  for (NSView *view in @[ _chip, name, _number ]) [self addSubview:view];
  return self;
}
- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  const CGFloat height = self.textField.fittingSize.height;
  const CGFloat y      = std::round(0.5 * (size.height - height));
  _chip.frame          = NSMakeRect(2, 3, 28, size.height - 6);
  _number.frame        = NSMakeRect(size.width - 36, y, 34, height);
  self.textField.frame = NSMakeRect(36, y, std::max<CGFloat>(1, size.width - 74), height);
}
@end

@interface NTPalettePanel () <NSTableViewDataSource, NSTableViewDelegate, NSTextFieldDelegate>
@end

@implementation NTPalettePanel {
  NSPopUpButton *_pages;
  NSTextField *_pageName;  // over the list of pages while it is typed in
  NSScrollView *_scroll;
  NSTableView *_list;
  NSButton *_add;
  NSTextField *_none;
  NSBox *_line;
  NTColorWheel *_wheel;
  NSTextField *_labels[kChannelCount];
  // Twice, the first ones disabled: to show the others takes much less time than
  // to enable a slider, and this is at every other layer
  NSTextField *_numbers[2][kChannelCount];
  NTSlider *_sliders[2][kChannelCount];
  BOOL _hasColor;  // which of them are shown
  BOOL _isShowing, _isToShow;
  int _renamed;  // the style whose name is typed in, or -1
  std::vector<std::wstring> _shownPages;
  NSInteger _rows;
}

- (instancetype)initWithFrame:(NSRect)frame {
  if (!(self = [super initWithFrame:frame])) return nil;
  NSFont *font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  _renamed     = -1;

  _pages                       = [[NSPopUpButton alloc] init];
  _pages.controlSize           = NSControlSizeSmall;
  _pages.font                  = font;
  _pages.refusesFirstResponder = YES;
  _pages.accessibilityLabel    = @"Page";
  _pages.target                = self;
  _pages.action                = @selector(pageChosen:);
  _pageName                    = [self fieldAs:@"Page Name"];
  _pageName.hidden             = YES;

  _list                 = [[NSTableView alloc] init];
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"style"];
  column.resizingMask   = NSTableColumnAutoresizingMask;
  [_list addTableColumn:column];
  _list.style                   = NSTableViewStyleFullWidth;
  _list.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  _list.headerView              = nil;
  _list.rowHeight               = kRow;
  _list.intercellSpacing        = NSMakeSize(0, 0);
  _list.allowsEmptySelection    = YES;
  _list.allowsMultipleSelection = NO;
  _list.refusesFirstResponder   = YES;  // the keys stay the canvas's
  _list.dataSource              = self;
  _list.delegate                = self;
  _list.target                  = self;
  _list.doubleAction            = @selector(renameClicked:);
  _list.accessibilityLabel      = @"Styles";
  _scroll                       = [[NSScrollView alloc] init];
  _scroll.documentView          = _list;
  _scroll.hasVerticalScroller   = YES;
  _scroll.autohidesScrollers    = YES;
  _scroll.borderType            = NSBezelBorder;

  _add = [NSButton buttonWithTitle:@"New Style" target:self action:@selector(addStyle:)];
  _add.controlSize           = NSControlSizeSmall;
  _add.font                  = font;
  _add.refusesFirstResponder = YES;
  _add.accessibilityLabel    = @"New Style";
  _none                      = label(@"No palette here");
  _none.textColor            = NSColor.secondaryLabelColor;
  _none.alignment            = NSTextAlignmentCenter;
  _line                      = [[NSBox alloc] init];
  _line.boxType              = NSBoxSeparator;

  _wheel                    = [[NTColorWheel alloc] initWithFrame:NSZeroRect];
  _wheel.accessibilityLabel = @"Color Wheel";
  _wheel.target             = self;
  _wheel.action             = @selector(wheeled:);
  for (NSView *view in @[ _pages, _pageName, _scroll, _none, _add, _line, _wheel ])
    [self addSubview:view];
  for (int i = 0; i < kChannelCount; ++i) {
    _labels[i] = label(kChannels[i].label);
    [self addSubview:_labels[i]];
    for (int on = 0; on < 2; ++on) {
      NTSlider *slider             = [[NTSlider alloc] init];
      slider.controlSize           = NSControlSizeSmall;
      slider.minValue              = 0;
      slider.maxValue              = ShellPalette::most(kChannels[i].channel);
      slider.continuous            = YES;
      slider.refusesFirstResponder = YES;
      slider.accessibilityLabel    = kChannels[i].name;
      slider.target                = self;
      slider.action                = @selector(slid:);
      slider.tag                   = i;
      _sliders[on][i]              = slider;
      _numbers[on][i]              = [self fieldAs:kChannels[i].name];
      _numbers[on][i].tag          = i;
      for (NSControl *control in @[ slider, _numbers[on][i] ]) {
        control.hidden  = !on;
        control.enabled = on;
        [self addSubview:control];
      }
    }
  }
  _hasColor = YES;
  [self place];
  [self show];
  return self;
}

- (NSTextField *)fieldAs:(NSString *)name {
  NSTextField *field       = [NSTextField textFieldWithString:@""];
  field.controlSize        = NSControlSizeSmall;
  field.font               = [NSFont monospacedDigitSystemFontOfSize:NSFont.smallSystemFontSize
                                                              weight:NSFontWeightRegular];
  field.cell.scrollable    = YES;
  field.delegate           = self;
  field.accessibilityLabel = name;
  return field;
}

- (BOOL)isFlipped {
  return YES;
}

- (void)setFrameSize:(NSSize)size {
  [super setFrameSize:size];
  [self place];
}

// The colour at the bottom, the styles in what is left
- (void)place {
  const CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
  const CGFloat inside = std::max<CGFloat>(1, width - 2 * kMargin);
  CGFloat y            = kMargin;
  _pages.frame         = NSMakeRect(kMargin, y, inside, _pages.fittingSize.height);
  _pageName.frame      = NSMakeRect(kMargin, y, inside, _pageName.fittingSize.height);
  y += std::max(NSHeight(_pages.frame), NSHeight(_pageName.frame)) + kGap;

  const CGFloat numbers = 2 * kGap + kChannelCount * kLine + kMargin;
  // (less of the wheel in a low window)
  const CGFloat wheel = std::min(kWheel, std::max<CGFloat>(0, height - y - numbers - 130));
  const CGFloat below = wheel + numbers;
  const CGFloat list  = std::max<CGFloat>(1, height - y - kButton - 2 * kGap - below);
  _scroll.frame       = NSMakeRect(kMargin, y, inside, list);
  _none.frame         = NSMakeRect(kMargin, y + 10, inside, _none.fittingSize.height);
  [_list sizeLastColumnToFit];
  y += list + kGap;
  _add.frame = NSMakeRect(kMargin, y, _add.fittingSize.width, kButton);
  y += kButton + kGap;
  _line.frame = NSMakeRect(0, y - 1, width, 1);
  y += kGap;
  _wheel.frame  = NSMakeRect(kMargin, y, inside, wheel);
  _wheel.hidden = wheel < 40;
  y += wheel + kGap;
  for (int i = 0; i < kChannelCount; ++i, y += kLine) {
    const auto put = [&](NSView *view, CGFloat x, CGFloat w) {
      const CGFloat h = view.fittingSize.height;
      view.frame      = NSMakeRect(x, y + std::round(0.5 * (kLine - h)), w, h);
    };
    put(_labels[i], kMargin, 14);
    for (int on = 0; on < 2; ++on) {
      put(_sliders[on][i], kMargin + 16, std::max<CGFloat>(1, inside - 16 - 42));
      put(_numbers[on][i], width - kMargin - 36, 36);
    }
  }
}

//------------------------------------------------------------------------------
// What it shows

- (void)setPalette:(ShellPalette *)palette {
  _palette = palette;
  [self show];
}

- (void)changed:(ShellPalette::Change)change {
  if (change == ShellPalette::Change::Styles)
    [self show];
  else
    [self showValues];
}

- (void)show {
  // (not under what is being typed in: that is over first)
  if (_isShowing) {
    _isToShow = YES;
    return;
  }
  _isShowing = YES;
  // Only what is not as it was: this is at every other layer
  const std::vector<std::wstring> pages =
      _palette ? _palette->pages() : std::vector<std::wstring>();
  const bool isThere = _palette && !_palette->isEmpty();
  if (pages != _shownPages || isThere != (_pages.numberOfItems > 0)) {
    [_pages removeAllItems];
    for (const std::wstring &page : pages)
      [_pages.menu addItemWithTitle:toNSString(page) action:nil keyEquivalent:@""];
    if (isThere) {
      [_pages.menu addItem:NSMenuItem.separatorItem];
      [_pages.menu addItemWithTitle:@"New Page" action:nil keyEquivalent:@""];
      [_pages.menu addItemWithTitle:@"Rename Page" action:nil keyEquivalent:@""];
    }
    _shownPages = pages;
  }
  // Without a palette the rows are only hidden: they are soon needed again. And
  // what is in them is for showValues
  const NSInteger rows = isThere ? _palette->styles().size() : _rows;
  if (rows != _rows || _renamed >= 0) {  // (it ends the typing, too)
    _rows = rows;
    [_list reloadData];
  }
  _list.hidden = !isThere;
  _isShowing   = NO;
  if (_isToShow) {
    _isToShow = NO;
    [self show];
    return;
  }
  [self showValues];
}

- (void)showValues {
  if (_isShowing) return;
  _isShowing           = YES;
  const bool isThere   = _palette && !_palette->isEmpty();
  const bool canChange = isThere && !_palette->isLocked();
  const bool hasColor  = canChange && _palette->hasColor();
  _none.hidden         = isThere;
  _pages.enabled       = isThere;
  _add.enabled         = canChange;
  if (isThere) {
    [_pages selectItemAtIndex:_palette->page()];
    [_pages itemWithTitle:@"New Page"].enabled   = canChange;
    const std::vector<ShellPaletteStyle> &styles = _palette->styles();
    NSInteger current                            = -1;
    for (size_t i = 0; i < styles.size(); ++i) {
      if (styles[i].id == _palette->current()) current = i;
      if (NTStyleCell *cell = [_list viewAtColumn:0 row:i makeIfNecessary:NO])
        [self fill:cell with:styles[i]];
    }
    if (current != _list.selectedRow) {
      if (current < 0)
        [_list deselectAll:nil];
      else {
        [_list selectRowIndexes:[NSIndexSet indexSetWithIndex:current] byExtendingSelection:NO];
        [_list scrollRowToVisible:current];
      }
    }
  }
  _wheel.enabled = hasColor;
  _wheel.color   = isThere ? _palette->wheelColor() : ColorWheel::Color();
  if (hasColor != _hasColor) {
    BOOL isTyped = NO;
    for (int i = 0; i < kChannelCount; ++i) {
      // (what was being typed was for a colour that is not here any more)
      if (_numbers[_hasColor][i].currentEditor) isTyped = [_numbers[_hasColor][i] abortEditing];
      _sliders[_hasColor][i].hidden = _numbers[_hasColor][i].hidden = YES;
      _sliders[hasColor][i].hidden = _numbers[hasColor][i].hidden = NO;
    }
    _hasColor = hasColor;
    if (isTyped && _typed) _typed();
  }
  for (int i = 0; i < kChannelCount; ++i) {
    NTSlider *slider    = _sliders[_hasColor][i];
    NSTextField *number = _numbers[_hasColor][i];
    const int value     = isThere ? _palette->channel(kChannels[i].channel) : 0;
    if (!slider.isDragging && slider.integerValue != value) slider.integerValue = value;
    NSString *text = isThere && _palette->hasColor() ? @(value).stringValue : @"";
    if (!number.currentEditor && ![number.stringValue isEqualToString:text])
      number.stringValue = text;
  }
  _isShowing = NO;
}

- (void)fill:(NTStyleCell *)cell with:(const ShellPaletteStyle &)style {
  NSString *name = toNSString(style.name);
  if (!cell.textField.currentEditor) {
    if (style.isAutopaint) name = [name stringByAppendingString:@" (autopaint)"];
    if (![cell.textField.stringValue isEqualToString:name]) cell.textField.stringValue = name;
  }
  cell.number.stringValue           = @(style.id).stringValue;
  cell.textField.accessibilityLabel = [NSString stringWithFormat:@"Style %d", style.id];
  NTChip *chip                      = cell.chip;
  // (one with a pattern does not say what of it has changed)
  if (chip.palette != _palette || chip.style != style.id || chip.color != style.color ||
      !style.isPlain || !chip.isPlain)
    chip.needsDisplay = YES;
  chip.palette = _palette;
  chip.style   = style.id;
  chip.color   = style.color;
  chip.isPlain = style.isPlain;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)table {
  return _rows;
}

- (NSView *)tableView:(NSTableView *)table
    viewForTableColumn:(NSTableColumn *)column
                   row:(NSInteger)row {
  NTStyleCell *cell = [table makeViewWithIdentifier:@"style" owner:self];
  if (!cell) {
    cell                    = [[NTStyleCell alloc] initWithFrame:NSMakeRect(0, 0, 100, kRow)];
    cell.identifier         = @"style";
    cell.textField.delegate = self;
  }
  if (_palette && row < (NSInteger)_palette->styles().size())
    [self fill:cell with:_palette->styles()[row]];
  return cell;
}

//------------------------------------------------------------------------------
// What the user does with it

- (void)tableViewSelectionDidChange:(NSNotification *)note {
  if (_isShowing || !_palette) return;
  const NSInteger row = _list.selectedRow;
  if (row >= 0 && row < (NSInteger)_palette->styles().size())
    _palette->select(_palette->styles()[row].id);
  [self showValues];  // a click beside them all chooses none, and one is
}

- (void)addStyle:(id)sender {
  if (_palette) _palette->addStyle();
}

- (void)pageChosen:(NSPopUpButton *)pages {
  if (!_palette) return;
  const NSInteger chosen = pages.indexOfSelectedItem, count = _palette->pages().size();
  if (chosen < count)
    _palette->showPage((int)chosen);
  else if (chosen == count + 1)
    _palette->addPage();
  else if (!_palette->isLocked()) {
    [self.window makeFirstResponder:nil];  // (another name is done with first)
    _pageName.stringValue = toNSString(_palette->pages()[_palette->page()]);
    _pageName.hidden      = NO;
    _pages.hidden         = YES;
    [self.window makeFirstResponder:_pageName];
  }
  [self showValues];
}

- (void)renameClicked:(id)sender {
  const NSInteger row = _list.clickedRow;
  if (!_palette || _palette->isLocked() || row < 0 || row >= (NSInteger)_palette->styles().size())
    return;
  [self.window makeFirstResponder:nil];
  NTStyleCell *cell          = [_list viewAtColumn:0 row:row makeIfNecessary:YES];
  _renamed                   = _palette->styles()[row].id;
  cell.textField.stringValue = toNSString(_palette->styles()[row].name);
  cell.textField.editable    = YES;
  [self.window makeFirstResponder:cell.textField];
}

- (void)slid:(NTSlider *)slider {
  if (_palette)
    _palette->setChannel(kChannels[slider.tag].channel, (int)std::round(slider.doubleValue),
                         slider.isDragging);
}

- (void)wheeled:(NTColorWheel *)wheel {
  if (_palette) _palette->setWheelColor(wheel.color, wheel.isDragging);
}

- (void)endNames {
  _pageName.hidden = YES;
  _pages.hidden    = NO;
  _renamed         = -1;
}

- (void)controlTextDidEndEditing:(NSNotification *)note {
  NSTextField *field        = note.object;
  NSString *text            = field.stringValue;
  const std::wstring typed  = ::to_wstring(text.UTF8String);
  const int renamed         = _renamed;
  const NSInteger how       = [note.userInfo[@"NSTextMovement"] integerValue];
  NTPalettePanel *__weak me = self;
  if (field == _pageName) {
    if (_pageName.hidden) return;
    [self endNames];
    if (_palette) _palette->renamePage(_palette->page(), typed);
  } else if (field.isEditable && [field.superview isKindOfClass:NTStyleCell.class]) {
    field.editable = NO;
    [self endNames];
    if (_palette && renamed >= 0) _palette->renameStyle(renamed, typed);
  } else if (_palette) {
    const ShellPalette::Channel channel = kChannels[field.tag].channel;
    NSScanner *scanner                  = [NSScanner scannerWithString:text];
    double number;
    if ([scanner scanDouble:&number] &&
        ![text isEqualToString:@(_palette->channel(channel)).stringValue])
      _palette->setChannel(channel, (int)std::round(std::min(std::max(number, 0.), 255.)));
  }
  // (it does not take another text before this is over)
  dispatch_async(dispatch_get_main_queue(), ^{
    [me showValues];
  });
  if (how == NSTextMovementReturn && _typed) _typed();
}

- (BOOL)control:(NSControl *)control
               textView:(NSTextView *)editor
    doCommandBySelector:(SEL)command {
  if (command != @selector(cancelOperation:)) return NO;
  [control abortEditing];
  if ([control.superview isKindOfClass:NTStyleCell.class]) ((NSTextField *)control).editable = NO;
  [self endNames];
  [self showValues];
  if (_typed) _typed();
  return YES;
}

@end
