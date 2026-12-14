// A small application with two menus besides its own, for build.py: what
// hands.m reads of a menu bar. It shows nothing and does not come to the front.

#import <AppKit/AppKit.h>

int main(void) {
  @autoreleasepool {
    NSApplication *app = NSApplication.sharedApplication;
    app.activationPolicy = NSApplicationActivationPolicyAccessory;
    NSMenu *bar = [NSMenu new];
    for (NSString *title in @[@"menus", @"File", @"Edit"]) {
      NSMenuItem *item = [bar addItemWithTitle:title action:nil keyEquivalent:@""];
      item.submenu = [[NSMenu alloc] initWithTitle:title];
      [item.submenu addItemWithTitle:[title stringByAppendingString:@" item"] action:@selector(terminate:) keyEquivalent:@""];
    }
    app.mainMenu = bar;
    [app run];
  }
}
