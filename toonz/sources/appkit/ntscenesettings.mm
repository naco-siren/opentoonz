#import "ntscenesettings.h"

#import "ntform.h"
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

+ (void)showOn:(NSWindow *)window
      settings:(const ShellSceneSettings &)settings
          then:(void (^)(void))then {
  NTSceneSettings *form = [[NTSceneSettings alloc] initWithSettings:settings];
  // (the block keeps it for as long as it is there)
  [window beginSheet:form->_sheet
      completionHandler:^(NSModalResponse response) {
        if (response == NSModalResponseOK) [form use];
        if (then) then();
      }];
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

  _width           = ntFormField(@"Width", 64, self);
  _height          = ntFormField(@"Height", 64, self);
  _width.alignment = _height.alignment = NSTextAlignmentRight;

  _rate                      = [[NSComboBox alloc] initWithFrame:NSZeroRect];
  _rate.accessibilityLabel   = @"Frame Rate";
  _rate.delegate             = self;
  _rate.numberOfVisibleItems = ShellSceneSettings::rates().size();
  for (double rate : ShellSceneSettings::rates())
    [_rate addItemWithObjectValue:toNSString(ShellSceneSettings::rateText(rate))];
  [_rate.widthAnchor constraintEqualToConstant:84].active = YES;

  _note            = ntFormNote(300);
  NSGridView *grid = ntFormGrid(@[
    @[ ntFormLabel(@"Size:"), _preset ],
    @[
      NSGridCell.emptyContentView,
      ntFormRow(@[ _width, ntFormLabel(@"×"), _height, ntFormLabel(@"pixels") ])
    ],
    @[ ntFormLabel(@"Frame Rate:"), ntFormRow(@[ _rate, ntFormLabel(@"frames per second") ]) ],
    @[ NSGridCell.emptyContentView, _note ],
  ]);
  _ok              = ntFormButton(@"OK", self, @selector(ok:), @"\r");
  _sheet           = ntFormWindow(
      @"Scene Settings",
      ntFormContent(grid, @[ ntFormButton(@"Cancel", self, @selector(cancel:), @"\033"), _ok ]));
  _sheet.initialFirstResponder = _width;

  const TDimension now = _settings->size();
  _width.stringValue   = @(now.lx).stringValue;
  _height.stringValue  = @(now.ly).stringValue;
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
  _ok.enabled    = isSize && isRate;
  NSString *note = @"Drawings stay as they are: only the edges of the picture move.";
  if (!isSize)
    note = [NSString stringWithFormat:@"The width and the height are 1 to %d pixels.",
                                      ShellSceneSettings::MaxSide];
  else if (!isRate)
    note = @"The frame rate is 1 to 100.";
  ntSetFormNote(_note, note, !_ok.enabled);
}

- (void)controlTextDidChange:(NSNotification *)note {
  [self changed];
}
// Return is OK in every field, and Escape is Cancel (the list of the rates
// takes them for itself)
- (BOOL)control:(NSControl *)control textView:(NSTextView *)text doCommandBySelector:(SEL)command {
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
