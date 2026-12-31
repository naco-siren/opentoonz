// NextToonzNative: the application on AppKit, without Qt and without OpenGL.
// Its first step (section 7 of doc/nexttoonz_native_shell_tools.md): open a
// scene, draw on the canvas, undo, save.
//
//   NextToonzNative -TOONZROOT <stuff folder> [<scene>]
//
// The stuff folder has to be given: there is no default yet, and no
// SystemVar.ini is read.

#import <AppKit/AppKit.h>

#import "ntappdelegate.h"

#include "tkeyvaluestore.h"
#include "ttextservice_apple.h"

#include "engine/ntengine.h"
#include "engine/ntstatus.h"
#include "stdfx/fxplaceholder.h"
#include "shell/shellmovie.h"
#include "stdfx/shaderprograms.h"

#include "tfilepath.h"
#include "tgcddispatcher.h"
#include "toonz/toonzfolders.h"
#include "ttextservice.h"

#include <cstdio>
#include <cstring>
#include <memory>

namespace {

void log(void *, nt::LogLevel level, const char *message) {
  if (level != nt::LogLevel::info) fprintf(stderr, "%s\n", message);
}

// The same files as the Qt application's, but for the one that would say where
// the stuff folder is, which the core looks for before it is told
std::unique_ptr<TKeyValueStore> openSettings(const TFilePath &path) {
  return path.getName() == "SystemVar" ? TKeyValueStore::empty() : TKeyValueStore::openIni(path);
}

}  // namespace

int main(int argc, char **argv) {
  @autoreleasepool {
    const char *root = nullptr, *scene = nullptr;
    for (int i = 1; i < argc; ++i) {
      if (!std::strcmp(argv[i], "-TOONZROOT") && i + 1 < argc)
        root = argv[++i];
      else if (argv[i][0] != '-')
        scene = argv[i];
      else {
        // Cocoa's own settings, -NSName value
        if (i + 1 < argc) ++i;
      }
    }
    BOOL isFolder;
    if (!root || ![NSFileManager.defaultManager fileExistsAtPath:@(root) isDirectory:&isFolder] ||
        !isFolder) {
      fprintf(stderr, "usage: %s -TOONZROOT <stuff folder> [<scene>]\n", argv[0]);
      return 2;
    }

    TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());
    TTextService::setService(textServiceOfApple());
    const char *const paths[] = {"TOONZROOT", root, nullptr};
    TKeyValueStore::setFactory(&openSettings);
    nt::EngineConfig config;
    config.programPath = argv[0];
    config.systemPaths = paths;
    config.log         = &log;
    // the fxs on the CPU; the rest keep their place in the scenes
    config.installFxs = [](void *) {
      FxPlaceholders::install();
      loadShaderInterfaces(ToonzFolder::getLibraryFolder() + TFilePath("shaders"));
    };
    nt::Status status;
    nt::Engine *engine = nt::Engine::create(config, &status);
    if (!engine) {
      fprintf(stderr, "%s: %s\n", argv[0], status.message());
      return 1;
    }
    initMovieIo();

    // from the folder it was started in
    NSString *path          = scene ? [NSURL fileURLWithPath:@(scene)].path : nil;
    // or the system adds "Start Dictation" to the menu Edit, and a D may be its
    [NSUserDefaults.standardUserDefaults registerDefaults:@{@"NSDisabledDictationMenuItem" : @YES}];
    NSApplication *app      = NSApplication.sharedApplication;
    app.activationPolicy    = NSApplicationActivationPolicyRegular;
    NTAppDelegate *delegate = [[NTAppDelegate alloc] initWithEngine:engine scene:path];
    app.delegate            = delegate;
    [app run];
  }
  return 0;
}
