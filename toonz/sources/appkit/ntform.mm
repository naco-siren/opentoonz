#import "ntform.h"

NSTextField *ntFormLabel(NSString *text) { return [NSTextField labelWithString:text]; }

NSTextField *ntFormField(NSString *name, CGFloat width, id<NSTextFieldDelegate> delegate) {
  NSTextField *field       = [NSTextField textFieldWithString:@""];
  field.accessibilityLabel = name;
  field.delegate           = delegate;
  field.cell.scrollable    = YES;
  [field.widthAnchor constraintEqualToConstant:width].active = YES;
  return field;
}

NSTextField *ntFormNote(CGFloat width) {
  NSTextField *note       = [NSTextField wrappingLabelWithString:@""];
  note.font               = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  note.accessibilityLabel = @"Note";
  [note.widthAnchor constraintEqualToConstant:width].active            = YES;
  [note.heightAnchor constraintGreaterThanOrEqualToConstant:30].active = YES;
  return note;
}

void ntSetFormNote(NSTextField *note, NSString *text, BOOL isWrong) {
  note.stringValue = text;
  note.textColor   = isWrong ? NSColor.systemRedColor : NSColor.secondaryLabelColor;
}

NSButton *ntFormButton(NSString *title, id target, SEL action, NSString *key) {
  NSButton *button          = [NSButton buttonWithTitle:title target:target action:action];
  button.keyEquivalent      = key;
  button.accessibilityLabel = title;
  [button.widthAnchor constraintGreaterThanOrEqualToConstant:76].active = YES;
  return button;
}

NSStackView *ntFormRow(NSArray<NSView *> *views) {
  NSStackView *row = [NSStackView stackViewWithViews:views];
  row.spacing      = 6;
  return row;
}

NSGridView *ntFormGrid(NSArray<NSArray<NSView *> *> *rows) {
  NSGridView *grid                  = [NSGridView gridViewWithViews:rows];
  grid.rowSpacing                   = 10;
  grid.columnSpacing                = 8;
  grid.rowAlignment                 = NSGridRowAlignmentFirstBaseline;
  [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
  return grid;
}

NSView *ntFormContent(NSView *body, NSArray<NSButton *> *buttons) {
  NSStackView *row = [NSStackView stackViewWithViews:buttons];
  row.spacing      = 10;
  NSView *around   = [[NSView alloc] initWithFrame:NSZeroRect];
  for (NSView *part in @[ body, row ]) {
    part.translatesAutoresizingMaskIntoConstraints = NO;
    [around addSubview:part];
  }
  [NSLayoutConstraint activateConstraints:@[
    [body.leadingAnchor constraintEqualToAnchor:around.leadingAnchor constant:20],
    [body.trailingAnchor constraintEqualToAnchor:around.trailingAnchor constant:-20],
    [body.topAnchor constraintEqualToAnchor:around.topAnchor constant:20],
    [row.topAnchor constraintEqualToAnchor:body.bottomAnchor constant:14],
    [row.trailingAnchor constraintEqualToAnchor:around.trailingAnchor constant:-20],
    [row.bottomAnchor constraintEqualToAnchor:around.bottomAnchor constant:-20],
  ]];
  return around;
}

NSWindow *ntFormWindow(NSString *title, NSView *content) {
  NSWindow *window          = [[NSWindow alloc] initWithContentRect:NSZeroRect
                                                          styleMask:NSWindowStyleMaskTitled
                                                            backing:NSBackingStoreBuffered
                                                              defer:YES];
  window.releasedWhenClosed = NO;
  window.title              = title;
  window.contentView        = content;
  [window setContentSize:content.fittingSize];
  return window;
}
