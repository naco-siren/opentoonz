// The standard image formats (Tiio::defineStd(), the image library's
// initImageIo()) registered once for the whole core test program without
// Qt, whichever suite asks first (an inline function's static is one per
// program). The toonzlib tests of the build with Qt register them in their
// main(), as the programs do.

#pragma once

#include "tiio_std.h"
#include "tnzimage.h"

inline void ensureStdFormatsWithoutQt() {
#ifndef QT_CORE_LIB
  static bool once = [] {
    Tiio::defineStd();
    initImageIo();
    return true;
  }();
  (void)once;
#endif
}
