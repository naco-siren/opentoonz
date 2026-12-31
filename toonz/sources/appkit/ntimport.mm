#import "ntimport.h"

#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#import "ntform.h"
#import "ntstrings.h"

#include "shell/shellapplication.h"
#include "shell/shellimport.h"

#include <algorithm>
#include <memory>

namespace {

const CGFloat kWidth = 330;

BOOL isRead(NSURL *file) {
  const std::vector<std::string> &types = ShellImport::types();
  const char *ending                    = file.pathExtension.lowercaseString.UTF8String;
  return ending && std::find(types.begin(), types.end(), ending) != types.end();
}

}  // namespace

@implementation NTImport {
  NSWindow *_window;  // the program's
  NSWindow *_sheet;
  std::unique_ptr<ShellImport> _import;
  std::vector<ShellImport::Problem> _problems;
  NSProgressIndicator *_bar;
  NSTimer *_timer;
}

+ (void)chooseOn:(NSWindow *)window app:(ShellApplication &)app {
  NSOpenPanel *panel            = [NSOpenPanel openPanel];
  panel.allowsMultipleSelection = YES;
  panel.prompt                  = @"Import";
  panel.message                 = @"The files are copied into the project.";
  NSMutableArray<UTType *> *all = [NSMutableArray array];
  for (const std::string &type : ShellImport::types())
    if (UTType *t = [UTType typeWithFilenameExtension:@(type.c_str())]) [all addObject:t];
  panel.allowedContentTypes = all;
  if ([panel runModal] == NSModalResponseOK) [self take:panel.URLs on:window app:app];
}

+ (NSArray<NSURL *> *)filesOf:(id<NSDraggingInfo>)drag {
  NSArray<NSURL *> *files = [drag.draggingPasteboard
      readObjectsForClasses:@[ NSURL.class ]
                    options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
  for (NSURL *file in files)
    if (isRead(file)) return files;
  return nil;
}

+ (void)take:(NSArray<NSURL *> *)files on:(NSWindow *)window app:(ShellApplication &)app {
  std::vector<TFilePath> paths;
  for (NSURL *file in files)
    paths.push_back(TFilePath(::to_wstring(std::string(file.path.UTF8String))));
  NTImport *import                         = [[NTImport alloc] init];
  import->_window                          = window;
  std::vector<ShellImport::Source> sources = ShellImport::look(paths, import->_problems);
  for (ShellImport::Source &source : sources)
    if (source.isToAsk && ![import askAbout:source]) return;
  if (sources.empty()) return [import tellProblems];
  import->_import.reset(new ShellImport(app, std::move(sources)));
  if (import->_import->start()) [import wait];
}

// One of a sequence was chosen. NO: nothing is imported after all.
- (BOOL)askAbout:(ShellImport::Source &)source {
  NSAlert *alert        = [[NSAlert alloc] init];
  alert.messageText     = [NSString
      stringWithFormat:@"“%@” is one of %zu numbered pictures. Do you want to import all of them?",
                       toNSString(source.chosen.withoutParentDir().getWideString()),
                       source.frames.size()];
  alert.informativeText = @"All of them become one layer, with a picture for each frame.";
  [alert addButtonWithTitle:[NSString stringWithFormat:@"Import All %zu", source.frames.size()]];
  [alert addButtonWithTitle:@"Only This One"];
  [alert addButtonWithTitle:@"Cancel"].keyEquivalent = @"\033";
  const NSModalResponse answer                       = [alert runModal];
  source.isWhole                                     = answer == NSAlertFirstButtonReturn;
  return answer != NSAlertThirdButtonReturn;
}

//------------------------------------------------------------------------------
// While it is copied

- (void)wait {
  // A few files are there at once. What the user does meanwhile waits: the
  // cells and the scene have to stay what they are.
  const CFTimeInterval began = CACurrentMediaTime();
  while (!_import->isCopied() && CACurrentMediaTime() - began < 0.5)
    [NSRunLoop.currentRunLoop runMode:NSModalPanelRunLoopMode
                           beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
  if (_import->isCopied()) return [self finish];

  _bar               = [[NSProgressIndicator alloc] initWithFrame:NSZeroRect];
  _bar.style         = NSProgressIndicatorStyleBar;
  _bar.indeterminate = NO;
  _bar.maxValue      = 1;
  [_bar.widthAnchor constraintEqualToConstant:kWidth].active = YES;
  NSStackView *body =
      [NSStackView stackViewWithViews:@[ _bar, ntFormLabel(@"Copying into the project…") ]];
  body.orientation = NSUserInterfaceLayoutOrientationVertical;
  body.alignment   = NSLayoutAttributeLeading;
  _sheet           = ntFormWindow(
      @"Import",
      ntFormContent(body, @[ ntFormButton(@"Cancel", self, @selector(cancel:), @"\033") ]));
  [_window beginSheet:_sheet completionHandler:nil];
  _timer = [NSTimer timerWithTimeInterval:0.05
                                   target:self
                                 selector:@selector(look)
                                 userInfo:nil
                                  repeats:YES];
  [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)look {
  _bar.doubleValue = _import->progress();
  if (!_import->isCopied()) return;
  [self close];
  [self finish];
}

// (the timer keeps this object)
- (void)close {
  [_timer invalidate];
  _timer = nil;
  [_window endSheet:_sheet];
}

- (void)cancel:(id)sender {
  _import->cancel();
  [self close];
}

- (void)finish {
  _import->finish();
  const std::vector<ShellImport::Problem> &problems = _import->problems();
  _problems.insert(_problems.end(), problems.begin(), problems.end());
  _import.reset();
  [self tellProblems];
}

- (void)tellProblems {
  if (_problems.empty()) return;
  NSAlert *alert   = [[NSAlert alloc] init];
  alert.alertStyle = NSAlertStyleWarning;
  if (_problems.size() == 1)
    alert.messageText = toNSString(_problems.front().text());
  else {
    const std::size_t shown = std::min<std::size_t>(_problems.size(), 8);
    alert.messageText =
        [NSString stringWithFormat:@"%zu files were not imported.", _problems.size()];
    NSMutableArray<NSString *> *lines = [NSMutableArray array];
    for (std::size_t i = 0; i < shown; ++i) [lines addObject:toNSString(_problems[i].text())];
    if (shown < _problems.size())
      [lines addObject:[NSString stringWithFormat:@"And %zu more.", _problems.size() - shown]];
    alert.informativeText = [lines componentsJoinedByString:@"\n"];
  }
  [alert runModal];
}

@end
