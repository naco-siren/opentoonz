#import "ntscenesettings.h"

#import "ntstrings.h"

#include <memory>

@implementation NTSceneSettings {
  std::unique_ptr<ShellSceneSettings> _settings;
  NSWindow *_sheet;
  NSPopUpButton *_preset;
  NSTextField *_width, *_height, *_note;
  NSComboBox *_rate;
  NSButton *_ok;
}

+ (void)showOn:(NSWindow *)window settings:(const ShellSceneSettings &)settings {
  NTSceneSettings *form = [[NTSceneSettings alloc] initWithSettings:settings];
  // (the block keeps it for as long as it is there)
  [window beginSheet:form->_sheet
      completionHandler:^(NSModalResponse response) {
        if (response == NSModalResponseOK) [form use];
      }];
}

- (NSTextField *)numberNamed:(NSString *)name {
  NSTextField *field       = [NSTextField textFieldWithString:@""];
  field.alignment          = NSTextAlignmentRight;
  field.accessibilityLabel = name;
  field.delegate           = self;
  [field.widthAnchor constraintEqualToConstant:64].active = YES;
  return field;
}

- (instancetype)initWithSettings:(const ShellSceneSettings &)settings {
  if (!(self = [super init])) return nil;
  _settings.reset(new ShellSceneSettings(settings));

  _preset = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  for (const ShellSceneSettings::Preset &preset : ShellSceneSettings::presets())
    [_preset addItemWithTitle:[NSString stringWithFormat:@"%s (%d × %d)", preset.name,
                                                         preset.size.lx, preset.size.ly]];
  [_preset addItemWithTitle:@"Custom"];
  _preset.accessibilityLabel = @"Size";
  _preset.target             = self;
  _preset.action             = @selector(presetChosen:);

  _width            = [self numberNamed:@"Width"];
  _height           = [self numberNamed:@"Height"];
  NSStackView *size = [NSStackView stackViewWithViews:@[
    _width, [NSTextField labelWithString:@"×"], _height, [NSTextField labelWithString:@"pixels"]
  ]];
  size.spacing      = 6;

  _rate                    = [[NSComboBox alloc] initWithFrame:NSZeroRect];
  _rate.accessibilityLabel = @"Frame Rate";
  _rate.delegate           = self;
  _rate.numberOfVisibleItems = ShellSceneSettings::rates().size();
  for (double rate : ShellSceneSettings::rates())
    [_rate addItemWithObjectValue:toNSString(ShellSceneSettings::rateText(rate))];
  [_rate.widthAnchor constraintEqualToConstant:84].active = YES;
  NSStackView *rate = [NSStackView stackViewWithViews:@[
    _rate, [NSTextField labelWithString:@"frames per second"]
  ]];
  rate.spacing      = 6;

  _note      = [NSTextField wrappingLabelWithString:@""];
  _note.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  _note.accessibilityLabel = @"Note";
  [_note.widthAnchor constraintEqualToConstant:300].active = YES;

  NSGridView *grid = [NSGridView gridViewWithViews:@[
    @[ [NSTextField labelWithString:@"Size:"], _preset ],
    @[ NSGridCell.emptyContentView, size ],
    @[ [NSTextField labelWithString:@"Frame Rate:"], rate ],
    @[ NSGridCell.emptyContentView, _note ],
  ]];
  grid.rowSpacing                       = 10;
  grid.columnSpacing                    = 8;
  grid.rowAlignment                     = NSGridRowAlignmentFirstBaseline;
  [grid columnAtIndex:0].xPlacement     = NSGridCellPlacementTrailing;
  [grid rowAtIndex:3].rowAlignment      = NSGridRowAlignmentNone;
  // as high with one line as with two
  [_note.heightAnchor constraintGreaterThanOrEqualToConstant:30].active = YES;

  NSButton *cancel     = [NSButton buttonWithTitle:@"Cancel" target:self action:@selector(cancel:)];
  cancel.keyEquivalent = @"\033";
  _ok                  = [NSButton buttonWithTitle:@"OK" target:self action:@selector(ok:)];
  _ok.keyEquivalent    = @"\r";
  for (NSButton *button in @[ cancel, _ok ]) {
    button.accessibilityLabel = button.title;
    [button.widthAnchor constraintGreaterThanOrEqualToConstant:76].active = YES;
  }
  NSStackView *buttons = [NSStackView stackViewWithViews:@[ cancel, _ok ]];
  buttons.spacing      = 10;

  NSView *around = [[NSView alloc] initWithFrame:NSZeroRect];
  for (NSView *part in @[ grid, buttons ]) {
    part.translatesAutoresizingMaskIntoConstraints = NO;
    [around addSubview:part];
  }
  [NSLayoutConstraint activateConstraints:@[
    [grid.leadingAnchor constraintEqualToAnchor:around.leadingAnchor constant:20],
    [grid.trailingAnchor constraintEqualToAnchor:around.trailingAnchor constant:-20],
    [grid.topAnchor constraintEqualToAnchor:around.topAnchor constant:20],
    [buttons.topAnchor constraintEqualToAnchor:grid.bottomAnchor constant:14],
    [buttons.trailingAnchor constraintEqualToAnchor:around.trailingAnchor constant:-20],
    [buttons.bottomAnchor constraintEqualToAnchor:around.bottomAnchor constant:-20],
  ]];

  _sheet = [[NSWindow alloc] initWithContentRect:NSZeroRect
                                       styleMask:NSWindowStyleMaskTitled
                                         backing:NSBackingStoreBuffered
                                           defer:YES];
  _sheet.releasedWhenClosed = NO;
  _sheet.title              = @"Scene Settings";
  _sheet.contentView        = around;
  [_sheet setContentSize:around.fittingSize];
  _sheet.initialFirstResponder = _width;

  const TDimension now = _settings->size();
  _width.stringValue  = @(now.lx).stringValue;
  _height.stringValue = @(now.ly).stringValue;
  _rate.stringValue    = toNSString(ShellSceneSettings::rateText(_settings->rate()));
  [self changed];
  return self;
}

- (BOOL)readSize:(TDimension &)size {
  const TDimension now = _settings->size();
  // (what a scene came with may be more than can be typed)
  const auto read = [](NSTextField *field, int was, int &side) {
    return ShellSceneSettings::readSide(field.stringValue.UTF8String, side) ||
           ([field.stringValue isEqualToString:@(was).stringValue] && (side = was, true));
  };
  return read(_width, now.lx, size.lx) && read(_height, now.ly, size.ly);
}

// The list, the note and the button follow what is in the fields
- (void)changed {
  TDimension size;
  double rate         = 0;
  const bool isSize   = [self readSize:size];
  const bool isRate   = ShellSceneSettings::readRate(_rate.stringValue.UTF8String, rate);
  const auto &presets = ShellSceneSettings::presets();
  std::size_t chosen  = 0;
  while (chosen < presets.size() && !(isSize && presets[chosen].size == size)) ++chosen;
  [_preset selectItemAtIndex:chosen];
  _ok.enabled = isSize && isRate;
  if (!isSize)
    _note.stringValue = [NSString
        stringWithFormat:@"The width and the height are 1 to %d pixels.", ShellSceneSettings::MaxSide];
  else if (!isRate)
    _note.stringValue = @"The frame rate is 1 to 100.";
  else
    _note.stringValue = @"Drawings stay as they are: only the edges of the picture move.";
  _note.textColor = _ok.enabled ? NSColor.secondaryLabelColor : NSColor.systemRedColor;
}

- (void)controlTextDidChange:(NSNotification *)note {
  [self changed];
}
// Return is OK in every field, and Escape is Cancel (the list of the rates
// takes them for itself)
- (BOOL)control:(NSControl *)control
               textView:(NSTextView *)text
    doCommandBySelector:(SEL)command {
  if (_rate.isAccessibilityExpanded) return NO;
  if (command == @selector(cancelOperation:)) return [self cancel:nil], YES;
  if (command != @selector(insertNewline:)) return NO;
  if (_ok.enabled)
    [_ok performClick:nil];
  else
    NSBeep();
  return YES;
}
- (void)comboBoxSelectionDidChange:(NSNotification *)note {
  // (it says so before the field has it)
  if (_rate.indexOfSelectedItem >= 0) _rate.stringValue = _rate.objectValueOfSelectedItem;
  [self changed];
}
- (void)presetChosen:(id)sender {
  const auto &presets     = ShellSceneSettings::presets();
  const std::size_t index = _preset.indexOfSelectedItem;
  if (index < presets.size()) {
    _width.stringValue  = @(presets[index].size.lx).stringValue;
    _height.stringValue = @(presets[index].size.ly).stringValue;
  } else
    [_sheet makeFirstResponder:_width];
  [self changed];
}

- (void)ok:(id)sender {
  [_sheet.sheetParent endSheet:_sheet returnCode:NSModalResponseOK];
}
- (void)cancel:(id)sender {
  [_sheet.sheetParent endSheet:_sheet returnCode:NSModalResponseCancel];
}

- (void)use {
  TDimension size;
  double rate = 0;
  if ([self readSize:size] && ShellSceneSettings::readRate(_rate.stringValue.UTF8String, rate))
    _settings->set(size, rate);
}

@end
