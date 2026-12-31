#pragma once

#import <AppKit/AppKit.h>

#include "shell/shellonionskin.h"

// How much is seen of the drawing at one mark of the onion skin: a slider, a
// number and "Auto", as the Qt application's OnionSkinOpacityPopup.
@interface NTOnionOpacity : NSPopover <NSPopoverDelegate>

- (instancetype)initWithSkin:(ShellOnionSkin *)skin mark:(const ShellOnionMark &)mark;

// The marks are others now: shows what there is, or closes.
- (void)marksChanged;

@end
