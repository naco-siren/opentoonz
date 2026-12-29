#pragma once

#import <AppKit/AppKit.h>

#include <string>
#include <vector>

// The tools that have a button and an item in the menu, in the order of the
// Qt application's tool bar and with its names, keys and pictures.
struct NTTool {
  NSString *title;
  const char *name;  // T_...
  NSString *key;     // a capital: with Shift; empty: none
  NSString *icon;    // ntToolIcon()'s
  bool isFirst;      // of a group
};

const std::vector<NTTool> &ntTools();

// nullptr: not one of them
const NTTool *ntTool(const std::string &name);
