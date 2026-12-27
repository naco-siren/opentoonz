#include "nttoolservices.h"

#import <AppKit/AppKit.h>

#import "ntstrings.h"

// Remembers which item of the menu was chosen
@interface NTChoice : NSObject
@property(nonatomic) int item;
- (void)chosen:(NSMenuItem *)item;
@end

@implementation NTChoice
- (void)chosen:(NSMenuItem *)item {
  _item = (int)item.tag;
}
@end

namespace {

// \p defaultButton counts from 0; the answer from 1, 0: dismissed
int run(NSAlert *alert, const std::vector<std::wstring> &buttons, int defaultButton) {
  for (size_t i = 0; i < buttons.size(); ++i) {
    NSButton *button = [alert addButtonWithTitle:toNSString(buttons[i])];
    if (button.keyEquivalent.length == 0 || [button.keyEquivalent isEqualToString:@"\r"])
      button.keyEquivalent = (int)i == defaultButton ? @"\r" : @"";
  }
  const NSInteger answer = [alert runModal] - NSAlertFirstButtonReturn;
  return answer >= 0 && answer < (NSInteger)buttons.size() ? (int)answer + 1 : 0;
}

}  // namespace

void NTToolServices::ask(const std::wstring &question, const std::vector<std::wstring> &buttons,
                         int defaultButton, std::function<void(int)> answer) {
  NSAlert *alert    = [[NSAlert alloc] init];
  alert.messageText = toNSString(question);
  answer(run(alert, buttons, defaultButton));
}

void NTToolServices::askRemembered(const RememberedQuestion &question,
                                   std::function<void(int, bool)> answer) {
  NSAlert *alert                = [[NSAlert alloc] init];
  alert.alertStyle              = NSAlertStyleWarning;
  alert.messageText             = toNSString(question.title);
  alert.informativeText         = toNSString(question.question);
  alert.showsSuppressionButton  = YES;
  alert.suppressionButton.title = toNSString(question.remember);
  const int button              = run(alert, question.buttons, question.defaultButton);
  answer(button, alert.suppressionButton.state == NSControlStateValueOn);
}

void NTToolServices::choose(const std::vector<std::wstring> &items, int current,
                            std::function<void(int)> answer) {
  NTChoice *choice = [[NTChoice alloc] init];
  choice.item      = -1;
  NSMenu *menu     = [[NSMenu alloc] init];
  for (size_t i = 0; i < items.size(); ++i) {
    NSMenuItem *item = [menu addItemWithTitle:toNSString(items[i])
                                       action:@selector(chosen:)
                                keyEquivalent:@""];
    item.target      = choice;
    item.tag         = (NSInteger)i;
    item.state       = (int)i == current ? NSControlStateValueOn : NSControlStateValueOff;
  }
  [menu popUpMenuPositioningItem:nil atLocation:NSEvent.mouseLocation inView:nil];
  answer(choice.item);
}

void NTToolServices::warn(const std::wstring &title, const std::wstring &text) {
  NSAlert *alert        = [[NSAlert alloc] init];
  alert.alertStyle      = NSAlertStyleWarning;
  alert.messageText     = toNSString(title);
  alert.informativeText = toNSString(text);
  [alert runModal];
}
