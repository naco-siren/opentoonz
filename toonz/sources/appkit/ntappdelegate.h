#pragma once

#import <AppKit/AppKit.h>

class ShellRecovery;

namespace nt {
class Engine;
}

// The program: one window with the canvas, the menus, the scene that is open.
@interface NTAppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation>

// \p engine is the delegate's from now on; \p scene (may be nil) is opened
// once the window is there.
- (instancetype)initWithEngine:(nt::Engine *)engine scene:(NSString *)scene;

// What the menus do once a panel has answered; NO: it was not done, and the
// user was told why.
- (BOOL)openSceneAt:(NSString *)path;
- (BOOL)saveSceneAs:(NSString *)path;

// The copies of what is not saved; for tests.
- (ShellRecovery *)recovery;

@end
