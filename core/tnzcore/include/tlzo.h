#pragma once

#ifndef TLZO_INCLUDED
#define TLZO_INCLUDED

#include "tcommon.h"

#include <cstddef>
#include <cstdint>

#undef DVAPI
#undef DVVAR
#ifdef TRASTERIMAGE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The compressed blocks inside .tlv and .tzl files: the stream LZO1X
//! decompressors read. Our own code, with nothing of the LZO library in it:
//! written from the description of the format in the Linux kernel's
//! documentation ("LZO stream format as understood by Linux's LZO
//! decompressor", https://docs.kernel.org/staging/lzo.html, version 0 of the
//! stream), which says what the bytes mean and leaves open how a compressor
//! finds its matches. See doc/nexttoonz_macos_min.md, section 5.
namespace tlzo {

//! The most bytes compress() writes for size bytes.
DVAPI size_t compressBound(size_t size);

//! Compresses size bytes into dst, which has room for compressBound(size);
//! returns how many it wrote. The same input gives the same bytes on every
//! platform. size is below 4 GB (0 is returned otherwise).
DVAPI size_t compress(const uint8_t *src, size_t size, uint8_t *dst);

//! Decompresses into dst, which has to come out exactly dstSize bytes long
//! with nothing of src left. False for anything else: never reads or writes
//! outside the two, whatever src holds (dst is then partly written).
DVAPI bool decompress(const uint8_t *src, size_t size, uint8_t *dst,
                      size_t dstSize);

}  // namespace tlzo

#endif
