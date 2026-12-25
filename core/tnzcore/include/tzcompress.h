#pragma once

#ifndef TZCOMPRESS_H
#define TZCOMPRESS_H

#include "tcommon.h"

#include <cstddef>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! zlib compression in the format of Qt's qCompress() and qUncompress():
//! the uncompressed size as 4 bytes, big-endian, then a zlib stream. The fx
//! cache writes its cells to disk in it (TCacheResource); it used qCompress()
//! until step 10f of doc/nexttoonz_core_noqt.md, and the bytes are the same.
namespace TZCompress {

//! As qCompress(data, size, level): \p level -1 is zlib's default.
DVAPI std::vector<char> compress(const void *data, std::size_t size,
                                 int level = -1);

//! As qUncompress(): the uncompressed bytes, or false (and \p out empty)
//! when the data is not in that format. Bytes after the zlib stream are
//! ignored, as by qUncompress().
DVAPI bool uncompress(const void *data, std::size_t size,
                      std::vector<char> &out);

}  // namespace TZCompress

#endif
