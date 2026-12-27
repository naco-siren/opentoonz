#pragma once

#import <Foundation/Foundation.h>

#include "tconvert.h"

#include <string>

inline NSString *toNSString(const std::string &utf8) {
  NSString *s = [NSString stringWithUTF8String:utf8.c_str()];
  return s ? s : @"";
}
inline NSString *toNSString(const std::wstring &text) { return toNSString(::to_string(text)); }
