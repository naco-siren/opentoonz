#import "ntappdelegate.h"

#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#import "ntcanvasview.h"
#import "ntexportform.h"
#import "ntimport.h"
#import "ntmainview.h"
#import "ntoptionsbar.h"
#import "ntpalettepanel.h"
#import "ntscenesettings.h"
#import "ntstrings.h"
#import "nttilerenderer.h"
#import "nttimelinepanel.h"
#import "nttoolbox.h"
#import "nttools.h"
#include "nttoolservices.h"

#include "engine/ntengine.h"
#include "shell/shellapplication.h"
#include "shell/shelldocument.h"
#include "shell/shellexport.h"
#include "shell/shellpalette.h"
#include "shell/shellplayback.h"
#include "shell/shellsound.h"
#include "shell/shellrecovery.h"
#include "shell/shelltext.h"
#include "shell/shellcommands.h"
#include "shell/shellonionskin.h"
#include "shell/shelltimeline.h"
#include "shell/shelltooloptions.h"
#include "shell/shellviewport.h"
#include "tools/tool.h"
#include "tools/toolcommandids.h"

#include "toonz/preferences.h"

#include "tenv.h"
#include "tmessage.h"
#include "ttextservice.h"

#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

const struct {
  NSString *title;
  ViewerPicture::Gesture gesture;
} kGestures[] = {{@"Sharpen Tile by Tile", ViewerPicture::Gesture::Sharpen},
                 {@"Sharpen All at Once", ViewerPicture::Gesture::Together},
                 {@"Keep the Last Picture", ViewerPicture::Gesture::Hold}};

// Kept with what the tools keep, in profiles/env of the stuff folder
TEnv::StringVar WindowFrame("NativeWindowFrame", "");
TEnv::IntVar ZoomGesture("NativeZoomGesture", 0);
TEnv::IntVar TimelineFrameWidth("NativeTimelineFrameWidth", 18);

void tellUser(NSString *text, NSAlertStyle style) {
  NSAlert *alert    = [[NSAlert alloc] init];
  alert.alertStyle  = style;
  alert.messageText = text;
  [alert runModal];
}

// What the core has to say: a file it could not save, and why
void showMessage(const TMessage &message) {
  NSString *text = toNSString(messagePlainText(message));
  if (message.level == TMessage::Info) {
    NSLog(@"%@", text);
    return;
  }
  const NSAlertStyle style =
      message.level == TMessage::Error ? NSAlertStyleCritical : NSAlertStyleWarning;
  if (NSThread.isMainThread)
    tellUser(text, style);
  else
    dispatch_async(dispatch_get_main_queue(), ^{
      tellUser(text, style);
    });
}

UTType *sceneType() { return [UTType typeWithFilenameExtension:@"tnz"]; }

class DocumentHost final : public ShellDocument::Host {
public:
  Answer askToSave(const std::wstring &name) override {
    NSAlert *alert = [[NSAlert alloc] init];
    alert.messageText =
        [NSString stringWithFormat:@"Do you want to save the changes you made to the scene “%@”?",
                                   toNSString(name)];
    alert.informativeText = @"Your changes will be lost if you don’t save them.";
    [alert addButtonWithTitle:@"Save"];
    NSButton *no                 = [alert addButtonWithTitle:@"Don’t Save"];
    no.hasDestructiveAction      = YES;
    no.keyEquivalent             = @"d";
    no.keyEquivalentModifierMask = NSEventModifierFlagCommand;
    [alert addButtonWithTitle:@"Cancel"];
    switch ([alert runModal]) {
    case NSAlertFirstButtonReturn:
      return Answer::Save;
    case NSAlertSecondButtonReturn:
      return Answer::DontSave;
    default:
      return Answer::Cancel;
    }
  }
  bool askToContinue(const std::wstring &question) override {
    NSAlert *alert    = [[NSAlert alloc] init];
    alert.alertStyle  = NSAlertStyleWarning;
    alert.messageText = toNSString(question);
    [alert addButtonWithTitle:@"Continue"];
    [alert addButtonWithTitle:@"Cancel"];
    return [alert runModal] == NSAlertFirstButtonReturn;
  }
  bool askWhereToSave(TFilePath &path) override {
    NSSavePanel *panel         = [NSSavePanel savePanel];
    panel.allowedContentTypes  = @[ sceneType() ];
    panel.nameFieldStringValue = @"untitled";
    if ([panel runModal] != NSModalResponseOK) return false;
    path = TFilePath(::to_wstring(panel.URL.path.UTF8String));
    return true;
  }
  void tell(const std::wstring &message) override {
    tellUser(toNSString(message), NSAlertStyleWarning);
  }
  Recovery askToRecover(const std::wstring &name, std::time_t when) override {
    NSString *time =
        [NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSince1970:double(when)]
                                       dateStyle:NSDateFormatterMediumStyle
                                       timeStyle:NSDateFormatterShortStyle];
    NSAlert *alert   = [[NSAlert alloc] init];
    alert.alertStyle = NSAlertStyleWarning;
    alert.messageText =
        [NSString stringWithFormat:@"Do you want to recover the unsaved changes to the scene “%@”?",
                                   toNSString(name)];
    alert.informativeText =
        [NSString stringWithFormat:
                      @"NextToonz ended unexpectedly. It has a copy of the scene from %@. Your own "
                      @"files are not changed until you save.",
                      time];
    [alert addButtonWithTitle:@"Recover"];
    [alert addButtonWithTitle:@"Ask Later"].keyEquivalent      = @"\033";
    [alert addButtonWithTitle:@"Discard"].hasDestructiveAction = YES;
    switch ([alert runModal]) {
    case NSAlertFirstButtonReturn:
      return Recovery::Recover;
    case NSAlertThirdButtonReturn:
      return Recovery::Discard;
    default:
      return Recovery::Later;
    }
  }
};

// Beside the settings, not in them: it is this Mac's, and big
TFilePath recoveryFolder() {
  NSString *support =
      NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)
          .firstObject;
  return TFilePath(
      ::to_wstring([support stringByAppendingPathComponent:@"NextToonz/recovery"].UTF8String));
}

class ViewportHost final : public ShellViewport::Host {
public:
  NTCanvasView *__weak view = nil;
  void (^tellSlow)(const std::vector<int> &columns);
  NTTileRenderer renderer;

  void redraw() override { view.needsDisplay = YES; }
  void redrawIn(double seconds) override { [view redrawIn:seconds]; }
  void tilesAreReady() override {
    if (m_isTold->exchange(true)) return;
    const auto isTold         = m_isTold;
    NTCanvasView *__weak then = view;
    dispatch_async(dispatch_get_main_queue(), ^{
      *isTold = false;
      [then tilesAreReady];
    });
  }
  ViewerPicture::TileStore &tileStore() override { return renderer; }
  void columnsAreSlow(const std::vector<int> &columns) override {
    if (tellSlow) tellSlow(columns);
  }
  void setToolCursor(int id) override { [view setToolCursor:id]; }
  void takeFocus() override {
    // not out of a text field, here or of another window: the pointer only
    // came by (SceneViewer::onEnter). A click ends what is typed in
    if (view.window.isKeyWindow && ![view.window.firstResponder isKindOfClass:NSText.class])
      [view.window makeFirstResponder:view];
  }
  void toolIsDisabled(const std::wstring &reason) override {
    tellUser(toNSString(reason), NSAlertStyleWarning);
  }

private:
  std::shared_ptr<std::atomic<bool>> m_isTold = std::make_shared<std::atomic<bool>>(false);
};

// Everything of the core's, in the order it is made
struct Shell {
  std::unique_ptr<nt::Engine> engine;
  ShellApplication app;
  DocumentHost documentHost;
  ViewportHost viewportHost;
  NTToolServices services;
  std::unique_ptr<ShellText> text;
  ShellDocument document;
  ShellViewport viewport;
  ShellRecovery recovery;

  explicit Shell(nt::Engine *e)
      : engine(e)
      , document(app, *e, documentHost)
      , viewport(app, viewportHost)
      , recovery(app, document, recoveryFolder()) {
    TToolServices::install(&services);
    if (TTextService::Service *service = TTextService::service()) {
      text.reset(new ShellText(*service));
      viewport.setText(text.get(), text->overlay());
    }
  }
  ~Shell() {
    document.close();
    TToolServices::install(nullptr);
  }
};

}  // namespace

@interface NTAppDelegate () <NTImporting>
@end

@implementation NTAppDelegate {
  std::unique_ptr<Shell> _shell;
  std::unique_ptr<ShellToolOptions> _options;
  std::unique_ptr<ShellPalette> _palette;
  std::unique_ptr<ShellTimeline> _timeline;
  std::unique_ptr<ShellLayers> _layers;
  std::unique_ptr<ShellCommands> _commands;
  std::unique_ptr<ShellOnionSkin> _onionSkin;
  std::unique_ptr<ShellPlayback> _playback;
  std::unique_ptr<ShellSound> _sound;
  NTPlayer *_player;
  NSString *_sceneToOpen;
  NSWindow *_window;
  NTCanvasView *_canvas;
  NTOptionsBar *_optionsBar;
  NTToolBox *_toolBox;
  NTPalettePanel *_palettePanel;
  NTTimelinePanel *_timelinePanel;
  NSTextField *_status;
  NSString *_frame;  // of the window, while it fills the screen
  NSString *_slow;   // which columns are, or nil
}

- (instancetype)initWithEngine:(nt::Engine *)engine scene:(NSString *)scene {
  if (!(self = [super init])) return nil;
  _shell.reset(new Shell(engine));
  _sceneToOpen = scene;
  setMessageSink(&showMessage);
  return self;
}

//------------------------------------------------------------------------------
// The menus

- (NSMenu *)addMenu:(NSString *)title to:(NSMenu *)bar {
  NSMenuItem *item = [bar addItemWithTitle:title action:nil keyEquivalent:@""];
  item.submenu     = [[NSMenu alloc] initWithTitle:title];
  return item.submenu;
}

- (NSMenuItem *)add:(NSString *)title
             action:(SEL)action
                key:(NSString *)key
              flags:(NSEventModifierFlags)flags
                 to:(NSMenu *)menu {
  NSMenuItem *item               = [menu addItemWithTitle:title action:action keyEquivalent:key];
  item.keyEquivalentModifierMask = flags;
  return item;
}

// What is done to what is selected, by the names, and with the keys, of the Qt
// application. (The first three are also for a text that is typed in)
- (NSMenuItem *)add:(NSString *)title
            command:(const char *)command
                key:(NSString *)key
              flags:(NSEventModifierFlags)flags
                 to:(NSMenu *)menu {
  NSMenuItem *item = [self add:title action:@selector(useCommand:) key:key flags:flags to:menu];
  item.representedObject = @(command);
  return item;
}

- (void)addEdits:(NSMenu *)menu {
  const NSEventModifierFlags command = NSEventModifierFlagCommand;
  [self add:@"Cut" action:@selector(cut:) key:@"x" flags:command to:menu];
  [self add:@"Copy" action:@selector(copy:) key:@"c" flags:command to:menu];
  [self add:@"Paste Insert" action:@selector(paste:) key:@"v" flags:command to:menu];
  // (what is called delete on a keyboard of Apple's; the canvas has the other)
  [self add:@"Delete" command:"MI_Clear" key:@"\b" flags:0 to:menu];
  [self add:@"Insert" command:"MI_Insert" key:@"" flags:0 to:menu];
}

- (void)addNewLevels:(NSMenu *)menu {
  [self add:@"New Toonz Raster Level" command:"MI_NewToonzRasterLevel" key:@"" flags:0 to:menu];
  [self add:@"New Vector Level" command:"MI_NewVectorLevel" key:@"" flags:0 to:menu];
  [self add:@"New Raster Level" command:"MI_NewRasterLevel" key:@"" flags:0 to:menu];
}

- (void)addCells:(NSMenu *)menu {
  NSMenu *reframe = [self addMenu:@"Reframe" to:menu];
  [self add:@"Reframe on 1's" command:"MI_Reframe1" key:@"" flags:0 to:reframe];
  [self add:@"Reframe on 2's" command:"MI_Reframe2" key:@"" flags:0 to:reframe];
  [self add:@"Reframe on 3's" command:"MI_Reframe3" key:@"" flags:0 to:reframe];
  [self add:@"Reframe on 4's" command:"MI_Reframe4" key:@"" flags:0 to:reframe];
  NSMenu *step = [self addMenu:@"Step" to:menu];
  [self add:@"Increase Step" command:"MI_IncreaseStep" key:@"'" flags:0 to:step];
  [self add:@"Decrease Step" command:"MI_DecreaseStep" key:@";" flags:0 to:step];
  [menu addItem:NSMenuItem.separatorItem];
  [self add:@"Create Blank Drawing"
      command:"MI_CreateBlankDrawing"
          key:@"d"
        flags:NSEventModifierFlagOption
           to:menu];
  [self add:@"Duplicate Drawing" command:"MI_Duplicate" key:@"d" flags:0 to:menu];
}

// Those of the menu of the Qt application's ruler, and the key of its main one
- (void)addOnionSkin:(NSMenu *)menu {
  [self add:@"Onion Skin Toggle" action:@selector(toggleOnionSkin:) key:@"/" flags:0 to:menu];
  [self add:@"Extend Onion Skin To Scene"
      action:@selector(extendOnionSkin:)
         key:@""
       flags:0
          to:menu];
  [menu addItem:NSMenuItem.separatorItem];
  typedef ShellOnionSkin::Which Which;
  [self add:@"Clear All Onion Skin Markers"
      action:@selector(clearOnionSkin:)
         key:@""
       flags:0
          to:menu]
      .tag = int(Which::All);
  [self add:@"Clear All Fixed Onion Skin Markers"
      action:@selector(clearOnionSkin:)
         key:@""
       flags:0
          to:menu]
      .tag = int(Which::Fixed);
  [self add:@"Clear All Relative Onion Skin Markers"
      action:@selector(clearOnionSkin:)
         key:@""
       flags:0
          to:menu]
      .tag = int(Which::Moving);
}

- (void)makeMenus {
  const NSEventModifierFlags command = NSEventModifierFlagCommand;
  const NSEventModifierFlags shift   = NSEventModifierFlagShift;
  NSMenu *bar                        = [[NSMenu alloc] init];

  NSMenu *own    = [self addMenu:@"NextToonz Native" to:bar];
  NSString *name = @"NextToonz Native";
  [self add:[@"About " stringByAppendingString:name]
      action:@selector(orderFrontStandardAboutPanel:)
         key:@""
       flags:0
          to:own];
  [own addItem:NSMenuItem.separatorItem];
  [self add:[@"Hide " stringByAppendingString:name]
      action:@selector(hide:)
         key:@"h"
       flags:command
          to:own];
  [own addItem:NSMenuItem.separatorItem];
  [self add:[@"Quit " stringByAppendingString:name]
      action:@selector(terminate:)
         key:@"q"
       flags:command
          to:own];

  NSMenu *file = [self addMenu:@"File" to:bar];
  [self add:@"New Scene" action:@selector(newScene:) key:@"n" flags:command to:file];
  [self add:@"Open Scene…" action:@selector(openScene:) key:@"o" flags:command to:file];
  [file addItem:NSMenuItem.separatorItem];
  [self add:@"Close" action:@selector(closeWindow:) key:@"w" flags:command to:file];
  [self add:@"Save" action:@selector(saveScene:) key:@"s" flags:command to:file];
  [self add:@"Save As…" action:@selector(saveSceneAsPanel:) key:@"s" flags:command | shift to:file];
  [file addItem:NSMenuItem.separatorItem];
  [self add:@"Import…" action:@selector(importFiles:) key:@"i" flags:command to:file];
  [self add:@"Scene Settings…" action:@selector(showSceneSettings:) key:@"" flags:0 to:file];
  [self add:@"Export…" action:@selector(exportScene:) key:@"e" flags:command to:file];

  NSMenu *edit = [self addMenu:@"Edit" to:bar];
  [self add:@"Undo" action:@selector(undoLast:) key:@"z" flags:command to:edit];
  [self add:@"Redo" action:@selector(redoLast:) key:@"z" flags:command | shift to:edit];
  [edit addItem:NSMenuItem.separatorItem];
  [self addEdits:edit];

  NSMenu *level = [self addMenu:@"Level" to:bar];
  [self addNewLevels:[self addMenu:@"New" to:level]];

  NSMenu *cells = [self addMenu:@"Cells" to:bar];
  [self addCells:cells];

  NSMenu *view = [self addMenu:@"View" to:bar];
  [self add:@"Zoom In" action:@selector(zoomIn:) key:@"+" flags:command to:view];
  [self add:@"Zoom Out" action:@selector(zoomOut:) key:@"-" flags:command to:view];
  [self add:@"Reset View" action:@selector(resetView:) key:@"0" flags:command to:view];
  [self add:@"Fit to Window" action:@selector(fitView:) key:@"9" flags:command to:view];
  [self add:@"Reset Zoom" action:@selector(resetZoom:) key:@"" flags:0 to:view];
  // until it is known which of them is liked best
  NSMenu *zooming = [self addMenu:@"While Zooming" to:view];
  for (const auto &way : kGestures) {
    NSMenuItem *item = [self add:way.title
                          action:@selector(useGesture:)
                             key:@""
                           flags:0
                              to:zooming];
    item.tag         = &way - kGestures;
  }
  [view addItem:NSMenuItem.separatorItem];
  [self addOnionSkin:[self addMenu:@"Onion Skin" to:view]];
  [view addItem:NSMenuItem.separatorItem];
  [self add:@"Enter Full Screen"
      action:@selector(toggleFullScreen:)
         key:@"f"
       flags:command | NSEventModifierFlagControl
          to:view];

  // the arrow keys do these on the canvas: here they would keep them from
  // the tools
  NSMenu *go = [self addMenu:@"Go" to:bar];
  [self add:@"Previous Frame" action:@selector(previousFrame:) key:@"," flags:shift to:go];
  [self add:@"Next Frame" action:@selector(nextFrame:) key:@"." flags:shift to:go];
  [self add:@"Previous Column" action:@selector(previousColumn:) key:@"" flags:0 to:go];
  [self add:@"Next Column" action:@selector(nextColumn:) key:@"" flags:0 to:go];
  [go addItem:NSMenuItem.separatorItem];
  typedef ShellPlayback::How How;
  [self add:@"Play" action:@selector(play:) key:@"p" flags:0 to:go].tag = int(How::Once);
  [self add:@"Loop" action:@selector(play:) key:@"l" flags:0 to:go].tag = int(How::Loop);

  NSMenu *tools = [self addMenu:@"Tools" to:bar];
  for (const NTTool &tool : ntTools()) {
    if (tool.isFirst) [tools addItem:NSMenuItem.separatorItem];
    NSMenuItem *item = [self add:tool.title
                          action:@selector(useTool:)
                             key:tool.key
                           flags:0
                              to:tools];
    item.tag         = &tool - ntTools().data();
  }

  NSApp.windowsMenu = [self addMenu:@"Window" to:bar];
  [self add:@"Minimize"
      action:@selector(performMiniaturize:)
         key:@"m"
       flags:command
          to:NSApp.windowsMenu];
  NSApp.mainMenu = bar;
}

- (BOOL)validateMenuItem:(NSMenuItem *)item {
  // while there is a form over the window only that is worked with
  if (!_shell || _window.attachedSheet) return NO;
  // letters that are being typed in are no shortcuts
  if ([_window.firstResponder isKindOfClass:NSText.class] && item.keyEquivalent.length &&
      !(item.keyEquivalentModifierMask & NSEventModifierFlagCommand) &&
      NSApp.currentEvent.type == NSEventTypeKeyDown)
    return NO;
  if (item.action == @selector(useTool:)) {
    const bool isCurrent =
        _shell->app.getCurrentTool()->getRequestedToolName() == ntTools()[item.tag].name;
    item.state = isCurrent ? NSControlStateValueOn : NSControlStateValueOff;
  } else if (item.action == @selector(useGesture:)) {
    const bool isCurrent = _shell->viewport.gesture() == kGestures[item.tag].gesture;
    item.state           = isCurrent ? NSControlStateValueOn : NSControlStateValueOff;
  } else if (item.action == @selector(play:)) {
    const bool isThis = _player.isPlaying && int(_playback->how()) == item.tag;
    item.state        = isThis ? NSControlStateValueOn : NSControlStateValueOff;
    return _playback != nullptr;
  } else if (item.action == @selector(exportScene:)) {
    return ShellExport::frameCount(_shell->app) > 0;
  } else if (item.action == @selector(removeMarkers:)) {
    return _playback && !_playback->range().isEmpty();
  } else if (item.action == @selector(toggleOnionSkin:) ||
             item.action == @selector(extendOnionSkin:) ||
             item.action == @selector(clearOnionSkin:)) {
    return [self validateOnionSkin:item];
  } else if (const char *command = [self commandOf:item])
    return _commands && _commands->isEnabled(command);
  return YES;
}

//------------------------------------------------------------------------------
// The window

- (void)makeWindow {
  const NSRect screen        = NSScreen.mainScreen.visibleFrame;
  const NSRect frame         = NSMakeRect(0, 0, std::min(1320., 0.8 * screen.size.width),
                                          std::min(840., 0.8 * screen.size.height));
  _window                    = [[NSWindow alloc]
      initWithContentRect:frame
                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                          NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                  backing:NSBackingStoreBuffered
                    defer:NO];
  _window.releasedWhenClosed = NO;
  _window.restorable         = NO;  // there is nothing to restore it with
  _window.tabbingMode        = NSWindowTabbingModeDisallowed;
  _window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
  _window.contentMinSize     = NSMakeSize(640, 420);
  _window.delegate           = self;

  NTAppDelegate *__weak me = self;
  _status                  = [NSTextField labelWithString:@""];
  _status.font             = [NSFont monospacedDigitSystemFontOfSize:NSFont.smallSystemFontSize
                                                              weight:NSFontWeightRegular];
  _canvas     = [[NTCanvasView alloc] initWithFrame:frame renderer:&_shell->viewportHost.renderer];
  _optionsBar = [[NTOptionsBar alloc] initWithFrame:NSZeroRect];
  _toolBox    = [[NTToolBox alloc] initWithUse:^(int tool) {
    [me useToolAt:tool];
  }];
  _palettePanel  = [[NTPalettePanel alloc] initWithFrame:NSZeroRect];
  _timelinePanel = [[NTTimelinePanel alloc] initWithFrame:NSZeroRect];
  _window.contentView = [[NTMainView alloc] initWithFrame:frame
                                                  options:_optionsBar
                                                    tools:_toolBox
                                                   canvas:_canvas
                                                 timeline:_timelinePanel
                                                  palette:_palettePanel
                                                   status:_status];

  _canvas.stepFrame        = ^(int by) {
    [me stepFrame:by];
  };
  _canvas.stepColumn = ^(int by) {
    [me stepColumn:by];
  };
  _canvas.importing             = self;
  _shell->viewportHost.view = _canvas;
  _shell->viewportHost.tellSlow = ^(const std::vector<int> &columns) {
    [me columnsAreSlow:columns];
  };
  _canvas.viewport = &_shell->viewport;
  _optionsBar.typed = ^{
    [me leaveOptions];
  };
  NTOptionsBar *__weak bar = _optionsBar;
  _options.reset(new ShellToolOptions(
      _shell->app, [bar](ShellToolOptions::Change change) { [bar changed:change]; }));
  _optionsBar.options = _options.get();
  _palettePanel.typed = ^{
    [me leaveOptions];
  };
  NTPalettePanel *__weak panel = _palettePanel;
  _palette.reset(new ShellPalette(
      _shell->app, [panel](ShellPalette::Change change) { [panel changed:change]; }));
  _palettePanel.palette = _palette.get();
  NTTimelinePanel *__weak line = _timelinePanel;
  _timeline.reset(new ShellTimeline(
      _shell->app, [line](ShellTimeline::Change change) { [line changed:change]; }));
  _timeline->setHorizontal(true);
  _timelinePanel.timeline = _timeline.get();
  _layers.reset(new ShellLayers(_shell->app));
  DocumentHost *host = &_shell->documentHost;
  _shell->app.setAsker(
      [host](const std::wstring &question) { return host->askToContinue(question); });
  _timelinePanel.importing = self;
  _timelinePanel.layers    = _layers.get();
  _timelinePanel.typed  = ^{
    [me leaveOptions];
  };
  _commands.reset(new ShellCommands(_shell->app, *_timeline, *_layers));
  NSMenu *cells = [[NSMenu alloc] initWithTitle:@"Cells"];
  [self addEdits:cells];
  [cells addItem:NSMenuItem.separatorItem];
  [self addCells:cells];
  _timelinePanel.menu = cells;
  NSMenu *layer       = [[NSMenu alloc] initWithTitle:@"Layer"];
  [self add:@"Delete" command:"MI_Clear" key:@"" flags:0 to:layer];
  [self add:@"Rename" action:@selector(renameLayer:) key:@"" flags:0 to:layer];
  [layer addItem:NSMenuItem.separatorItem];
  [self addNewLevels:layer];
  _timelinePanel.layerMenu = layer;
  _onionSkin.reset(new ShellOnionSkin(_shell->app, [line] { [line onionSkinChanged]; }));
  _timelinePanel.onionSkin = _onionSkin.get();
  _playback.reset(new ShellPlayback(_shell->app, [line] { [line playbackChanged]; }));
  _player                  = [[NTPlayer alloc] initWithCanvas:_canvas];
  _player.playback         = _playback.get();
  // (a program that tries this one out makes it silent)
  const char *volume = std::getenv("NEXTTOONZ_VOLUME");
  _sound.reset(new ShellSound(_shell->app, *_playback,
                              newSystemSoundOutput(volume ? std::atof(volume) : 1)));
  _player.sound = _sound.get();
  _timelinePanel.player    = _player;
  NSMenu *ruler            = [[NSMenu alloc] initWithTitle:@"Frames"];
  [self add:@"Set Start Marker" action:@selector(setStartMarker:) key:@"" flags:0 to:ruler];
  [self add:@"Set Stop Marker" action:@selector(setStopMarker:) key:@"" flags:0 to:ruler];
  [self add:@"Remove Markers" action:@selector(removeMarkers:) key:@"" flags:0 to:ruler];
  [ruler addItem:NSMenuItem.separatorItem];
  [self addOnionSkin:ruler];
  _timelinePanel.rulerMenu = ruler;
  [_window makeFirstResponder:_canvas];
  [_window center];
  [self recall];
}

//------------------------------------------------------------------------------
// What is still so the next time

- (void)recall {
  _timelinePanel.frameWidth = ShellTimelineLayout::nearestWidth(TimelineFrameWidth);
  const int gesture         = ZoomGesture;
  if (gesture > 0 && gesture < int(std::size(kGestures)))
    _shell->viewport.setGesture(kGestures[gesture].gesture);
  const std::string saved = WindowFrame;
  if (saved.empty()) return;
  const NSRect before = _window.frame;
  [_window setFrameFromString:@(saved.c_str())];
  // the screen it was on may be gone, or smaller now
  NSRect frame = _window.frame;
  for (NSScreen *screen in NSScreen.screens) {
    const NSRect all  = screen.visibleFrame;
    const NSRect seen = NSIntersectionRect(all, frame);
    if (seen.size.width < 200 || seen.size.height < 200 || NSMaxY(frame) > NSMaxY(all) + 1)
      continue;
    frame.size.width  = std::min(frame.size.width, all.size.width);
    frame.size.height = std::min(frame.size.height, all.size.height);
    [_window setFrame:frame display:NO];
    return;
  }
  [_window setFrame:before display:NO];
}

- (void)remember {
  if (!_shell || !_window) return;
  for (const auto &way : kGestures)
    if (way.gesture == _shell->viewport.gesture()) ZoomGesture = int(&way - kGestures);
  TimelineFrameWidth = int(_timelinePanel.frameWidth);
  WindowFrame        = std::string((_frame ?: _window.stringWithSavedFrame).UTF8String);
  TEnv::saveAllEnvVariables();
  Preferences::instance()->save();
}

- (void)windowWillEnterFullScreen:(NSNotification *)note {
  _frame = _window.stringWithSavedFrame;
}
- (void)windowDidExitFullScreen:(NSNotification *)note {
  _frame = nil;
}
- (void)windowDidFailToEnterFullScreen:(NSWindow *)window {
  _frame = nil;
}

// and not only at the end, which a program does not always come to
- (void)applicationDidResignActive:(NSNotification *)note {
  [self remember];
}

// Too large to be copied: they are drawn while everything else waits, which
// should not look as if there were no reason
- (void)columnsAreSlow:(const std::vector<int> &)columns {
  NSMutableArray<NSString *> *names = [NSMutableArray array];
  for (int column : columns) [names addObject:@(column + 1).stringValue];
  _slow = names.count ? [names componentsJoinedByString:@", "] : nil;
  if (_slow)
    NSLog(@"The images of column %@ are too large to be drawn in the background: the canvas "
          @"waits for them at every change.",
          _slow);
  [self updateStatus];
}

- (void)updateStatus {
  if (!_shell || !_window) return;
  ShellApplication &app = _shell->app;
  const std::string &name = app.getCurrentTool()->getRequestedToolName();
  const NTTool *known     = ntTool(name);
  NSString *tool          = known ? known->title : toNSString(name);
  [_toolBox setTool:name];
  NSString *status = [NSString stringWithFormat:@"Column %d    Frame %d    %@",
                                                app.getCurrentColumn()->getColumnIndex() + 1,
                                                app.getCurrentFrame()->getFrame() + 1, tool];
  if (_slow)
    status = [status stringByAppendingFormat:@"    Column %@: too large, drawn slowly", _slow];
  if (![_status.stringValue isEqualToString:status]) _status.stringValue = status;
  NSString *title = toNSString(_shell->document.name());
  if (![_window.title isEqualToString:title]) _window.title = title;
}

// The mark in the close button. What the tools change does not all say so, so
// it is looked at when an event has been dealt with
- (void)updateEdited {
  const BOOL isEdited = _shell && _shell->document.isModified();
  if (_window.documentEdited != isEdited) _window.documentEdited = isEdited;
}

- (void)listen {
  NTAppDelegate *__weak me = self;
  ShellApplication &app    = _shell->app;
  const auto update        = [me] { [me updateStatus]; };
  app.getCurrentFrame()->addListener([update](TFrameHandleCore::Event) { update(); });
  app.getCurrentColumn()->addListener([update](TColumnHandleCore::Event) { update(); });
  app.getCurrentScene()->addListener(
      [update](const TSceneHandleCore::Notification &) { update(); });
  NTTimelinePanel *__weak line = _timelinePanel;
  app.getCurrentScene()->addListener([line](const TSceneHandleCore::Notification &n) {
    if (n.event == TSceneHandleCore::Event::SceneSwitched) [line reveal];
  });
  app.getCurrentTool()->addListener(
      [update](ToolHandleCore::Event, const std::string &) { update(); });
  app.getCurrentTool()->addListener(
      [me](ToolHandleCore::Event, const std::string &) { [me updateEdited]; });
}

//------------------------------------------------------------------------------
// The program

- (void)applicationWillFinishLaunching:(NSNotification *)note {
  NSWindow.allowsAutomaticWindowTabbing = NO;
  // every point of a stroke
  NSEvent.mouseCoalescingEnabled = NO;
  [self makeMenus];
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
  [self makeWindow];
  [self listen];
  _shell->app.getCurrentTool()->setTool(T_Brush);
  _shell->document.newScene();
  if (_sceneToOpen) [self openSceneAt:_sceneToOpen];
  _sceneToOpen = nil;
  [self updateStatus];
  [_window makeKeyAndOrderFront:nil];
  [NSApp activateIgnoringOtherApps:YES];
  if (_shell->recovery.offer()) [self updateStatus];
  [self keepCopy];
}

// Not while the pointer drags something, or the user is asked: the timer waits
- (void)keepCopy {
  if (!_shell) return;
  const double next = _shell->recovery.work();
  [self performSelector:@selector(keepCopy) withObject:nil afterDelay:next];
}

- (ShellRecovery *)recovery {
  return _shell ? &_shell->recovery : nullptr;
}

- (void)applicationDidUpdate:(NSNotification *)note {
  [self updateEdited];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app {
  if (_window.attachedSheet) {  // it may be exporting
    NSBeep();
    return NSTerminateCancel;
  }
  return !_shell || _shell->document.mayLeave() ? NSTerminateNow : NSTerminateCancel;
}

- (void)applicationWillTerminate:(NSNotification *)note {
  [NSObject cancelPreviousPerformRequestsWithTarget:self];
  [self remember];
  _optionsBar.options = nullptr;
  _options.reset();
  _palettePanel.palette = nullptr;
  _palette.reset();
  _player.playback = nullptr;
  _player.sound    = nullptr;
  _sound.reset();
  [_timelinePanel playbackChanged];
  _playback.reset();
  _timelinePanel.onionSkin = nullptr;
  _onionSkin.reset();
  _timelinePanel.timeline = nullptr;
  _timelinePanel.layers   = nullptr;
  _commands.reset();
  _layers.reset();
  _timeline.reset();
  _canvas.viewport = nullptr;
  setMessageSink(nullptr);
  _shell.reset();
}

// Not performClose: itself, or the system adds a "Close All" to the menu
- (void)closeWindow:(id)sender {
  [NSApp.keyWindow ?: _window performClose:sender];
}

- (BOOL)windowShouldClose:(NSWindow *)window {
  // the program has no other: it asks as it ends
  [NSApp terminate:nil];
  return NO;
}

//------------------------------------------------------------------------------
// What the menus do

- (BOOL)openSceneAt:(NSString *)path {
  return _shell->document.open(TFilePath(::to_wstring(path.UTF8String)));
}
- (BOOL)saveSceneAs:(NSString *)path {
  return _shell->document.saveAs(TFilePath(::to_wstring(path.UTF8String)));
}

- (void)newScene:(id)sender {
  _shell->document.newScene();
}
- (void)openScene:(id)sender {
  NSOpenPanel *panel        = [NSOpenPanel openPanel];
  panel.allowedContentTypes = @[ sceneType() ];
  if ([panel runModal] == NSModalResponseOK) [self openSceneAt:panel.URL.path];
}
- (void)saveScene:(id)sender {
  _shell->document.save();
}
- (void)saveSceneAsPanel:(id)sender {
  TFilePath path;
  if (_shell->documentHost.askWhereToSave(path)) _shell->document.saveAs(path);
}

- (void)showSceneSettings:(id)sender {
  if (_shell->app.getCurrentTool()->isToolBusy()) return;
  [_player stop];
  [NTSceneSettings showOn:_window settings:ShellSceneSettings(_shell->app) then:nil];
}
- (void)importFiles:(id)sender {
  if (![self mayImport]) return;
  [_player stop];
  [NTImport chooseOn:_window app:_shell->app];
}
- (BOOL)mayImport {
  return _shell && !_window.attachedSheet && !NSApp.modalWindow &&
         !_shell->app.getCurrentTool()->isToolBusy();
}
// After the drop is over: whoever it came from waits for that, and there may be
// something to ask
- (void)importDropped:(NSArray<NSURL *> *)files {
  NTAppDelegate *__weak me = self;
  dispatch_async(dispatch_get_main_queue(), ^{
    [me importNow:files];
  });
}
- (void)importNow:(NSArray<NSURL *> *)files {
  if (![self mayImport]) return;
  [NSApp activateIgnoringOtherApps:YES];
  [_player stop];
  [NTImport take:files on:_window app:_shell->app];
}
- (void)exportScene:(id)sender {
  if (_shell->app.getCurrentTool()->isToolBusy()) return;
  [_player stop];
  [NTExportForm showOn:_window app:_shell->app engine:*_shell->engine];
}

- (void)undoLast:(id)sender {
  if (!_shell->document.undo()) NSBeep();
}
- (void)redoLast:(id)sender {
  if (!_shell->document.redo()) NSBeep();
}

- (BOOL)validateOnionSkin:(NSMenuItem *)item {
  if (!_onionSkin || !Preferences::instance()->isOnionSkinEnabled()) return NO;
  const bool isToggle = item.action == @selector(toggleOnionSkin:);
  if (isToggle || item.action == @selector(extendOnionSkin:)) {
    const bool isOn = isToggle ? _onionSkin->isOn() : _onionSkin->isWholeScene();
    item.state      = isOn ? NSControlStateValueOn : NSControlStateValueOff;
    return YES;
  }
  const auto which = ShellOnionSkin::Which(item.tag);
  for (const ShellOnionMark &mark : _onionSkin->marks())
    if (which == ShellOnionSkin::Which::All ||
        mark.isFixed == (which == ShellOnionSkin::Which::Fixed))
      return YES;
  return NO;
}
- (void)toggleOnionSkin:(id)sender {
  if (_onionSkin) _onionSkin->setOn(!_onionSkin->isOn());
}
- (void)extendOnionSkin:(id)sender {
  if (_onionSkin) _onionSkin->setWholeScene(!_onionSkin->isWholeScene());
}
- (void)clearOnionSkin:(NSMenuItem *)item {
  if (_onionSkin) _onionSkin->clear(ShellOnionSkin::Which(item.tag));
}

- (const char *)commandOf:(NSMenuItem *)item {
  if (item.action == @selector(useCommand:)) return [item.representedObject UTF8String];
  return item.action == @selector(cut:)     ? "MI_Cut"
         : item.action == @selector(copy:)  ? "MI_Copy"
         : item.action == @selector(paste:) ? "MI_Paste"
                                            : nullptr;
}
- (void)run:(const char *)command {
  if (!_commands) return;
  const TCmdResult result = _commands->execute(command);
  if (!result.error.empty()) tellUser(toNSString(result.error), NSAlertStyleWarning);
}
- (void)renameLayer:(id)sender {
  [_timelinePanel renameLayer];
}
- (void)useCommand:(NSMenuItem *)item {
  [self run:[item.representedObject UTF8String]];
}
- (void)cut:(id)sender {
  [self run:"MI_Cut"];
}
- (void)copy:(id)sender {
  [self run:"MI_Copy"];
}
- (void)paste:(id)sender {
  [self run:"MI_Paste"];
}
- (void)deleteSelected:(id)sender {
  [self run:"MI_Clear"];
}

- (void)zoomBy:(double)factor {
  const TDimension size = _shell->viewport.size();
  _shell->viewport.zoom(TPointD(0.5 * size.lx, 0.5 * size.ly), factor);
}
- (void)zoomIn:(id)sender {
  [self zoomBy:1.25];
}
- (void)zoomOut:(id)sender {
  [self zoomBy:0.8];
}
- (void)resetView:(id)sender {
  _shell->viewport.resetView();
}
- (void)fitView:(id)sender {
  _shell->viewport.fitToCamera();
}
- (void)resetZoom:(id)sender {
  _shell->viewport.resetZoom();
}

- (void)useGesture:(NSMenuItem *)sender {
  _shell->viewport.setGesture(kGestures[sender.tag].gesture);
}

- (void)play:(NSMenuItem *)item {
  [_player play:ShellPlayback::How(item.tag)];
}
- (void)setStartMarker:(id)sender {
  if (_playback) _playback->setFrom(_timelinePanel.menuRow);
}
- (void)setStopMarker:(id)sender {
  if (_playback) _playback->setTo(_timelinePanel.menuRow);
}
- (void)removeMarkers:(id)sender {
  if (_playback) _playback->clearRange();
}

- (void)stepFrame:(int)by {
  [_player stop];
  _shell->document.stepFrame(by);
}
- (void)stepColumn:(int)by {
  _shell->document.stepColumn(by);
}
- (void)previousFrame:(id)sender {
  [self stepFrame:-1];
}
- (void)nextFrame:(id)sender {
  [self stepFrame:1];
}
- (void)previousColumn:(id)sender {
  [self stepColumn:-1];
}
- (void)nextColumn:(id)sender {
  [self stepColumn:1];
}

- (void)useTool:(NSMenuItem *)sender {
  [self useToolAt:(int)sender.tag];
}
- (void)useToolAt:(int)tool {
  [self leaveOptions];  // what is being typed in is still the old one's
  _shell->app.getCurrentTool()->setTool(ntTools()[tool].name);
}
- (void)leaveOptions {
  [_window makeFirstResponder:_canvas];
}

@end
