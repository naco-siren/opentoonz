#pragma once

#import <AppKit/AppKit.h>

// The parts of a small form that comes down over the window.

NSTextField *ntFormLabel(NSString *text);
//! Named for VoiceOver.
NSTextField *ntFormField(NSString *name, CGFloat width, id<NSTextFieldDelegate> delegate);
//! Small, of up to two lines, and as high with one of them.
NSTextField *ntFormNote(CGFloat width);
void ntSetFormNote(NSTextField *note, NSString *text, BOOL isWrong);
NSButton *ntFormButton(NSString *title, id target, SEL action, NSString *key);
//! What belongs together, side by side.
NSStackView *ntFormRow(NSArray<NSView *> *views);
//! Each row: a label (or NSGridCell.emptyContentView) and what it is of.
NSGridView *ntFormGrid(NSArray<NSArray<NSView *> *> *rows);
//! \p body with \p buttons at the lower right.
NSView *ntFormContent(NSView *body, NSArray<NSButton *> *buttons);
NSWindow *ntFormWindow(NSString *title, NSView *content);
