#pragma once

#import <AppKit/AppKit.h>

#include "shell/shellscenesettings.h"

// "Scene Settings…": the size and the frame rate, on a sheet of the window
// (section 10 of doc/nexttoonz_native_shell_tools.md).
@interface NTSceneSettings : NSObject <NSComboBoxDelegate>

// Down over \p window until one of its buttons is pressed; \p then (may be
// nil) is called when it is gone.
+ (void)showOn:(NSWindow *)window
      settings:(const ShellSceneSettings &)settings
          then:(void (^)(void))then;

@end
