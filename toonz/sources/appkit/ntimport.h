#pragma once

#import <AppKit/AppKit.h>

class ShellApplication;

// Files from elsewhere become layers of the scene (section 11 of
// doc/nexttoonz_native_shell_tools.md): asks what has to be asked, shows how
// far the copying is if it takes a while, and says what was not taken.
@interface NTImport : NSObject

// File > Import…: at the current cell
+ (void)chooseOn:(NSWindow *)window app:(ShellApplication &)app;
+ (void)take:(NSArray<NSURL *> *)files on:(NSWindow *)window app:(ShellApplication &)app;

// The files that are being dragged, if one of them can be read.
+ (NSArray<NSURL *> *)filesOf:(id<NSDraggingInfo>)drag;

@end

// What has files dropped on it asks this first.
@protocol NTImporting <NSObject>
- (BOOL)mayImport;
- (void)importDropped:(NSArray<NSURL *> *)files;  // to the current cell
@end
