#include "tnzqt.h"

#import <Foundation/Foundation.h>

// -[NSPersistentUIManager hasPersistentStateToRestore] answers NO when this
// default is set, and AppKit only shows its "reopen windows?" alert after a
// YES. The registration domain is enough for that lookup and, unlike a
// stored preference, is not shared with the NextToonz application that
// lives in the same bundle.
void TnzQt::disableWindowStateRestoration() {
  @autoreleasepool {
    [[NSUserDefaults standardUserDefaults] registerDefaults:@{
      @"ApplePersistenceIgnoreState" : @YES
    }];
  }
}

// AppKit and Qt read the bundle's Info.plist, which says these programs are
// NextToonz: with an icon in the Dock for each, and in front of the others.
// What this process has read of it is a dictionary that can be written.
void TnzQt::stayOutOfTheDock() {
  @autoreleasepool {
    NSDictionary *info = [[NSBundle mainBundle] infoDictionary];
    if ([info isKindOfClass:[NSMutableDictionary class]])
      ((NSMutableDictionary *)info)[@"LSUIElement"] = @YES;
  }
}
