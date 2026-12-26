// Qt draws text a little heavier in dark appearance, and macOS may switch by
// itself with the hour: the pictures are pinned in dark.

#import <AppKit/AppKit.h>

void useDarkAppearance() {
  NSApp.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
}
