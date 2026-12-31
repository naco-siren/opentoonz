#pragma once

#import <AppKit/AppKit.h>

class ShellApplication;
namespace nt {
class Engine;
}

// "Export…": the scene as a movie or as pictures, on a sheet of the window
// that stays while they are written (section 10 of
// doc/nexttoonz_native_shell_tools.md).
@interface NTExportForm : NSObject <NSTextFieldDelegate>

+ (void)showOn:(NSWindow *)window app:(ShellApplication &)app engine:(nt::Engine &)engine;

@end
