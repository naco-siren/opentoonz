#import "ntexportform.h"

#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#import "ntform.h"
#import "ntscenesettings.h"
#import "ntstrings.h"

#include "shell/shellapplication.h"
#include "shell/shellexport.h"
#include "shell/shellscenesettings.h"

#include <algorithm>
#include <memory>

namespace {

typedef ShellExport::Format Format;
typedef ShellExport::State State;

const struct {
  Format format;
  NSString *title, *note;
} kFormats[] = {
    {Format::Mp4, @"MP4 Movie (H.264)",
     @"Plays everywhere. It has no transparency: empty areas get the background color."},
    {Format::Mov, @"QuickTime Movie (ProRes 4444)",
     @"For editing, with transparency. The files are large."},
    {Format::Png, @"PNG Pictures", @"A file for each frame, with transparency."}};

const CGFloat kWidth = 330;

NSString *plural(NSInteger count, NSString *one) {
  return [NSString stringWithFormat:@"%ld %@%s", long(count), one, count == 1 ? "" : "s"];
}

NSString *duration(double seconds) {
  if (seconds >= 60)
    return [NSString
        stringWithFormat:@"%d min %d s", int(seconds + 0.5) / 60, int(seconds + 0.5) % 60];
  NSString *text = [NSString stringWithFormat:@"%.1f", seconds];
  if ([text hasSuffix:@".0"]) text = [text substringToIndex:text.length - 2];
  return [text stringByAppendingString:[text isEqualToString:@"1"] ? @" second" : @" seconds"];
}

}  // namespace

@implementation NTExportForm {
  ShellApplication *_app;
  nt::Engine *_engine;
  NSWindow *_window;  // the program's
  NSWindow *_sheet;
  std::unique_ptr<ShellExport> _export;

  // What is asked
  NSView *_asking;
  NSPopUpButton *_format, *_where;
  NSTextField *_name, *_ending, *_from, *_to, *_size, *_note;
  NSButton *_all, *_some, *_start;
  TFilePath _folder;

  // While it is written, and after
  NSProgressIndicator *_bar;
  NSTextField *_progress;
  NSButton *_cancel, *_show, *_done;
  NSTimer *_timer;
  id<NSObject> _activity;
  CFTimeInterval _lastLook;
}

+ (void)showOn:(NSWindow *)window app:(ShellApplication &)app engine:(nt::Engine &)engine {
  NTExportForm *form = [[NTExportForm alloc] init];
  form->_app         = &app;
  form->_engine      = &engine;
  form->_window      = window;
  [form makeForm];
  [form fill:ShellExport::settings(app)];
  [form show];
}

// (the block keeps the form for as long as it is there)
- (void)show {
  [_window beginSheet:_sheet
      completionHandler:^(NSModalResponse response) {
        if (response == NSModalResponseContinue) [self showSceneSettings];
      }];
}

//------------------------------------------------------------------------------
// What is asked

- (void)makeForm {
  _format                    = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  _format.accessibilityLabel = @"Format";
  _format.target             = self;
  _format.action             = @selector(changed);
  for (const auto &format : kFormats) [_format addItemWithTitle:format.title];

  _name   = ntFormField(@"Name", 220, self);
  _ending = ntFormLabel(@"");

  _where                    = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  _where.accessibilityLabel = @"Where";
  _where.target             = self;
  _where.action             = @selector(folderChosen:);
  [_where.widthAnchor constraintLessThanOrEqualToConstant:260].active = YES;

  _all  = [NSButton radioButtonWithTitle:@"All" target:self action:@selector(framesChosen:)];
  _some = [NSButton radioButtonWithTitle:@"From" target:self action:@selector(framesChosen:)];
  _all.accessibilityLabel  = @"All Frames";
  _some.accessibilityLabel = @"Some Frames";
  _from                    = ntFormField(@"First Frame", 52, self);
  _to                      = ntFormField(@"Last Frame", 52, self);
  _from.alignment = _to.alignment = NSTextAlignmentRight;

  _size                       = ntFormLabel(@"");
  NSButton *settings          = [NSButton buttonWithTitle:@"Scene Settings…"
                                                   target:self
                                                   action:@selector(sceneSettings:)];
  settings.controlSize        = NSControlSizeSmall;
  settings.font               = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  settings.accessibilityLabel = @"Scene Settings";
  _note                       = ntFormNote(kWidth);

  NSGridView *grid = ntFormGrid(@[
    @[ ntFormLabel(@"Format:"), _format ],
    @[ ntFormLabel(@"Name:"), ntFormRow(@[ _name, _ending ]) ],
    @[ ntFormLabel(@"Where:"), _where ],
    @[ ntFormLabel(@"Frames:"), _all ],
    @[ NSGridCell.emptyContentView, ntFormRow(@[ _some, _from, ntFormLabel(@"to"), _to ]) ],
    @[ ntFormLabel(@"Size:"), _size ],
    @[ NSGridCell.emptyContentView, settings ],
    @[ NSGridCell.emptyContentView, _note ],
  ]);
  _start           = ntFormButton(@"Export", self, @selector(start:), @"\r");
  _asking =
      ntFormContent(grid, @[ ntFormButton(@"Cancel", self, @selector(close:), @"\033"), _start ]);
  _sheet                       = ntFormWindow(@"Export", _asking);
  _sheet.initialFirstResponder = _name;
}

- (void)fill:(const ShellExport::Settings &)settings {
  for (NSInteger i = 0; i < NSInteger(std::size(kFormats)); ++i)
    if (kFormats[i].format == settings.format) [_format selectItemAtIndex:i];
  _name.stringValue = toNSString(settings.name);
  _from.stringValue = @(settings.from).stringValue;
  _to.stringValue   = @(settings.to).stringValue;
  _all.state        = settings.isAll ? NSControlStateValueOn : NSControlStateValueOff;
  _some.state       = settings.isAll ? NSControlStateValueOff : NSControlStateValueOn;
  _folder           = settings.folder;
  [self fillFolders];
  [self changed];
}

- (void)fillFolders {
  [_where removeAllItems];
  NSString *path = toNSString(_folder.getWideString());
  [_where addItemWithTitle:path.lastPathComponent];
  NSImage *icon         = [[NSWorkspace.sharedWorkspace iconForContentType:UTTypeFolder] copy];
  icon.size             = NSMakeSize(16, 16);
  _where.lastItem.image = icon;
  _where.toolTip        = path;
  [_where.menu addItem:NSMenuItem.separatorItem];
  [_where addItemWithTitle:@"Other…"];
}

// Whether it can be begun; if not, why
- (NSString *)read:(ShellExport::Settings &)settings {
  settings.format = kFormats[_format.indexOfSelectedItem].format;
  settings.folder = _folder;
  settings.name   = ::to_wstring(std::string(_name.stringValue.UTF8String));
  settings.isAll  = _all.state == NSControlStateValueOn;
  const int count = ShellExport::frameCount(*_app);
  settings.from   = 1;
  settings.to     = count;
  if (!ShellExport::isSizeGood(settings.format, ShellSceneSettings(*_app).size()))
    return @"An MP4 movie has 16 × 16 to 8192 × 4320 pixels. Choose another format or size.";
  if (count == 0) return @"The scene is empty: there is nothing to export.";
  // "shot.mp4" is meant to be that, and not shot.mp4.mp4
  const std::wstring ending =
      L"." + ::to_wstring(std::string(ShellExport::ending(settings.format)));
  if (settings.name.size() > ending.size() &&
      settings.name.compare(settings.name.size() - ending.size(), ending.size(), ending) == 0)
    settings.name.erase(settings.name.size() - ending.size());
  if (!ShellExport::isNameGood(settings.name))
    return _name.stringValue.length ? @"This name cannot be the name of a file."
                                    : @"The file needs a name.";
  if (!settings.isAll) {
    const bool isRange =
        ShellSceneSettings::readSide(_from.stringValue.UTF8String, settings.from) &&
        ShellSceneSettings::readSide(_to.stringValue.UTF8String, settings.to) &&
        settings.from <= settings.to && settings.to <= count;
    if (!isRange) return [NSString stringWithFormat:@"Choose frames from 1 to %d.", count];
  }
  return nil;
}

- (void)changed {
  ShellExport::Settings settings;
  NSString *wrong    = [self read:settings];
  const auto &format = kFormats[_format.indexOfSelectedItem];
  // .mp4, or .0001.png
  _ending.stringValue = toNSString(ShellExport::fileName(settings).substr(settings.name.size()));
  const int count     = ShellExport::frameCount(*_app);
  _all.title          = [NSString stringWithFormat:@"All (%@)", plural(count, @"frame")];

  const ShellSceneSettings scene(*_app);
  NSString *size =
      [NSString stringWithFormat:@"%d × %d, %@ fps", scene.size().lx, scene.size().ly,
                                 toNSString(ShellSceneSettings::rateText(scene.rate()))];
  if (!wrong)
    size = [size stringByAppendingFormat:@", %@", duration((settings.to - settings.from + 1) /
                                                           scene.rate())];
  _size.stringValue = size;
  _start.enabled    = !wrong;
  ntSetFormNote(_note, wrong ? wrong : format.note, wrong != nil);
}

- (void)controlTextDidChange:(NSNotification *)note {
  if (note.object == _from || note.object == _to) {
    _some.state = NSControlStateValueOn;
    _all.state  = NSControlStateValueOff;
  }
  [self changed];
}

// (two views hold them, so they do not know of each other)
- (void)framesChosen:(NSButton *)sender {
  _all.state  = sender == _all ? NSControlStateValueOn : NSControlStateValueOff;
  _some.state = sender == _some ? NSControlStateValueOn : NSControlStateValueOff;
  if (sender == _some) [_sheet makeFirstResponder:_from];
  [self changed];
}

- (void)folderChosen:(id)sender {
  if (_where.indexOfSelectedItem == 0) return;
  NSOpenPanel *panel         = [NSOpenPanel openPanel];
  panel.canChooseFiles       = NO;
  panel.canChooseDirectories = YES;
  panel.canCreateDirectories = YES;
  panel.prompt               = @"Choose";
  NSString *path             = toNSString(_folder.getWideString());
  BOOL isFolder              = NO;
  if ([NSFileManager.defaultManager fileExistsAtPath:path isDirectory:&isFolder] && isFolder)
    panel.directoryURL = [NSURL fileURLWithPath:path];
  if ([panel runModal] == NSModalResponseOK)
    _folder = TFilePath(::to_wstring(std::string(panel.URL.path.UTF8String)));
  [self fillFolders];
  [self changed];
}

- (void)sceneSettings:(id)sender {
  [_window endSheet:_sheet returnCode:NSModalResponseContinue];
}

- (void)showSceneSettings {
  [NTSceneSettings showOn:_window
                 settings:ShellSceneSettings(*_app)
                     then:^{
                       [self changed];
                       [self show];
                     }];
}

- (void)close:(id)sender {
  [_window endSheet:_sheet returnCode:NSModalResponseCancel];
}

- (BOOL)mayReplace:(const ShellExport::Settings &)settings {
  const std::vector<TFilePath> files = ShellExport::existing(settings);
  if (files.empty()) return YES;
  NSString *folder = toNSString(_folder.getWideString()).lastPathComponent;
  NSAlert *alert   = [[NSAlert alloc] init];
  alert.alertStyle = NSAlertStyleWarning;
  alert.messageText =
      files.size() == 1
          ? [NSString stringWithFormat:@"“%@” already exists. Do you want to replace it?",
                                       toNSString(files[0].withoutParentDir().getWideString())]
          : [NSString stringWithFormat:@"%zu of these pictures already exist. Do you want to "
                                       @"replace them?",
                                       files.size()];
  alert.informativeText =
      [NSString stringWithFormat:@"%@ in the folder “%@”, and nothing there changes until the "
                                 @"export is complete.",
                                 files.size() == 1 ? @"It is" : @"They are", folder];
  [alert addButtonWithTitle:@"Replace"].hasDestructiveAction = YES;
  [alert addButtonWithTitle:@"Cancel"].keyEquivalent         = @"\033";
  return [alert runModal] == NSAlertFirstButtonReturn;
}

//------------------------------------------------------------------------------
// While it is written

- (void)start:(id)sender {
  ShellExport::Settings settings;
  if ([self read:settings] || ![self mayReplace:settings]) return;
  [self makeProgress];
  _activity = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiated
                                                           reason:@"Export"];
  _export.reset(new ShellExport(*_app, *_engine));
  _lastLook = CACurrentMediaTime();
  _export->start(settings, [self] { [self lookAround]; });
  // (while the pointer holds a menu as well)
  _timer = [NSTimer timerWithTimeInterval:0.05
                                   target:self
                                 selector:@selector(work)
                                 userInfo:nil
                                  repeats:YES];
  [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
  [self work];
}

- (void)makeProgress {
  _bar               = [[NSProgressIndicator alloc] initWithFrame:NSZeroRect];
  _bar.style         = NSProgressIndicatorStyleBar;
  _bar.indeterminate = NO;
  _bar.minValue      = 0;
  _bar.maxValue      = 1;
  [_bar.widthAnchor constraintEqualToConstant:kWidth].active = YES;
  _progress                    = [NSTextField wrappingLabelWithString:@"Preparing…"];
  _progress.accessibilityLabel = @"Progress";
  _progress.font               = [NSFont monospacedDigitSystemFontOfSize:NSFont.systemFontSize
                                                                  weight:NSFontWeightRegular];
  [_progress.widthAnchor constraintEqualToConstant:kWidth].active           = YES;
  [_progress.heightAnchor constraintGreaterThanOrEqualToConstant:32].active = YES;
  NSStackView *body = [NSStackView stackViewWithViews:@[ _bar, _progress ]];
  body.orientation  = NSUserInterfaceLayoutOrientationVertical;
  body.alignment    = NSLayoutAttributeLeading;
  _cancel           = ntFormButton(@"Cancel", self, @selector(cancel:), @"\033");
  _show             = ntFormButton(@"Show in Finder", self, @selector(showInFinder:), @"");
  _done             = ntFormButton(@"Done", self, @selector(close:), @"\r");
  _show.hidden = _done.hidden = YES;
  [self setContent:ntFormContent(body, @[ _show, _cancel, _done ])];
}

// The form's middle and its upper edge stay
- (void)setContent:(NSView *)content {
  const NSRect had   = _sheet.frame;
  _sheet.contentView = content;
  NSRect frame       = [_sheet frameRectForContentRect:(NSRect){NSZeroPoint, content.fittingSize}];
  frame.origin.x     = NSMidX(had) - frame.size.width / 2;
  frame.origin.y     = NSMaxY(had) - frame.size.height;
  [_sheet setFrame:frame display:YES];
}

// Between two frames that are made ready, on the main thread, and then until the
// first one is rendered, for which the renderer needs it as well: what waits is
// done, if it waits for longer than a picture is on the screen.
- (void)lookAround {
  if (CACurrentMediaTime() - _lastLook < 0.008) return;
  [self showProgress:_export->work()];
  [_sheet displayIfNeeded];
  [CATransaction flush];
  // (not in the default mode, or what is to be done later is done now: the copy
  // of the scene is one of these)
  while (NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                             untilDate:nil
                                                inMode:NSEventTrackingRunLoopMode
                                               dequeue:YES])
    [NSApp sendEvent:event];
  _lastLook = CACurrentMediaTime();
}

- (void)showProgress:(State)state {
  const int done = _export->framesDone(), total = _export->framesTotal();
  if (!_cancel.enabled) {
    _progress.stringValue = @"Canceling…";
    return;
  }
  if (state == State::Preparing || done == 0) {
    _bar.doubleValue      = 0;
    _progress.stringValue = state == State::Preparing && total
                                ? [NSString stringWithFormat:@"Preparing frame %d of %d",
                                                             std::min(done + 1, total), total]
                                : @"Preparing…";
    return;
  }
  _bar.doubleValue = total ? double(done) / total : 0;
  _progress.stringValue =
      [NSString stringWithFormat:@"Frame %d of %d", std::min(done + 1, std::max(total, 1)), total];
}

- (void)work {
  if (!_export) return;
  const State state = _export->work();
  if (!_export->isOver()) return [self showProgress:state];
  [_timer invalidate];
  _timer = nil;
  [NSProcessInfo.processInfo endActivity:_activity];
  _activity = nil;
  if (state == State::Canceled) return [self close:nil];

  const std::vector<TFilePath> &files = _export->files();
  _cancel.hidden                      = YES;
  _done.hidden                        = NO;
  if (state == State::Done) {
    _bar.doubleValue = 1;
    _show.hidden     = NO;
    NSString *name   = toNSString(files[0].withoutParentDir().getWideString());
    _progress.stringValue =
        files.size() == 1 ? [NSString stringWithFormat:@"“%@” was exported.", name]
                          : [NSString stringWithFormat:@"%@ were exported, starting with “%@”.",
                                                       plural(files.size(), @"picture"), name];
  } else {
    _bar.hidden = YES;
    _progress.stringValue =
        [@"The scene was not exported. " stringByAppendingString:toNSString(_export->problem())];
    _progress.textColor      = NSColor.systemRedColor;
    _done.title              = @"Close";
    _done.accessibilityLabel = @"Close";
  }
  [self setContent:_sheet.contentView];
}

- (void)cancel:(id)sender {
  _cancel.enabled = NO;
  _export->cancel();
  [self showProgress:State::Rendering];
}

- (void)showInFinder:(id)sender {
  NSMutableArray<NSURL *> *urls = [NSMutableArray array];
  for (const TFilePath &file : _export->files())
    [urls addObject:[NSURL fileURLWithPath:toNSString(file.getWideString())]];
  [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:urls];
  [self close:sender];
}

@end
