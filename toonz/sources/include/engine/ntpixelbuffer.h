#pragma once

#include <cstddef>
#include <cstdint>

namespace nt {

// The pixels of a rendered frame as the engine hands them over (decision
// Q11-A, doc/nexttoonz_core_noqt.md section 10): premultiplied, the bytes
// of a pixel always in the order R, G, B, A in memory whatever the
// platform, rows from the top. It is what the renderer would give the
// image writer, so its hash is the buffer_pixels of doc/nexttoonz_cli.md,
// section 3. RenderJob fills it from step 11d on.
enum class PixelFormat : int {
  rgba8  = 0,  // 4 bytes a pixel
  rgba16 = 1,  // 8 bytes a pixel, each channel a little-endian uint16_t
};

enum PixelFlags : unsigned {
  premultiplied = 1u << 0,  // always set, for now
  linear        = 1u << 1,  // linear colour space (EXR output); else sRGB
};

struct PixelBuffer {
  int width            = 0;
  int height           = 0;
  std::size_t stride   = 0;  // bytes from one row to the next (>= width * pixel size)
  PixelFormat format   = PixelFormat::rgba8;
  unsigned flags       = premultiplied;
  const std::uint8_t *data = nullptr;  // owned by whoever handed it over
};

}  // namespace nt
