#pragma once

#ifndef TNZAPPLE_COREFOUNDATION_H
#define TNZAPPLE_COREFOUNDATION_H

// What the files of this folder need of Core Foundation.

#include <CoreFoundation/CoreFoundation.h>

#include <string>
#include <utility>

namespace TnzApple {

// Holds a Core Foundation object that it was handed with a reference.
template <class T>
class Ref {
  T m_ref;

public:
  explicit Ref(T ref = nullptr) : m_ref(ref) {}
  Ref(const Ref &other) : m_ref(other.m_ref) {
    if (m_ref) CFRetain(m_ref);
  }
  Ref(Ref &&other) : m_ref(other.m_ref) { other.m_ref = nullptr; }
  Ref &operator=(Ref other) {
    std::swap(m_ref, other.m_ref);
    return *this;
  }
  ~Ref() {
    if (m_ref) CFRelease(m_ref);
  }
  operator T() const { return m_ref; }
};

inline Ref<CFStringRef> string(const std::wstring &s) {
  static_assert(sizeof(wchar_t) == 4, "wchar_t is UTF-32 here");
  return Ref<CFStringRef>(CFStringCreateWithBytes(
      nullptr, (const UInt8 *)s.data(), CFIndex(s.size() * sizeof(wchar_t)),
      kCFStringEncodingUTF32LE, false));
}

inline std::wstring wideString(CFStringRef s) {
  if (!s) return std::wstring();
  const CFRange all = CFRangeMake(0, CFStringGetLength(s));
  CFIndex bytes     = 0;
  CFStringGetBytes(s, all, kCFStringEncodingUTF32LE, 0, false, nullptr, 0,
                   &bytes);
  std::wstring out(size_t(bytes) / sizeof(wchar_t), L'\0');
  CFStringGetBytes(s, all, kCFStringEncodingUTF32LE, 0, false, (UInt8 *)&out[0],
                   bytes, nullptr);
  return out;
}

}  // namespace TnzApple

#endif
