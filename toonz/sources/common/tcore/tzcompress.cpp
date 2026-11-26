// TZCompress (step 10f of doc/nexttoonz_core_noqt.md): qCompress() and
// qUncompress() of Qt 5 on zlib directly, byte for byte. No Qt.

#include "tzcompress.h"

#include <zlib.h>

std::vector<char> TZCompress::compress(const void *data, std::size_t size,
                                       int level) {
  // as qCompress(): no data gives a size of 0 and no stream
  if (size == 0) return std::vector<char>(4, '\0');
  if (level < -1 || level > 9) level = -1;

  uLongf len = compressBound((uLong)size);
  std::vector<char> out(4 + len);
  if (compress2((Bytef *)out.data() + 4, &len, (const Bytef *)data,
                (uLong)size, level) != Z_OK)
    return std::vector<char>();
  out.resize(4 + len);
  out[0] = (char)((size >> 24) & 0xff);
  out[1] = (char)((size >> 16) & 0xff);
  out[2] = (char)((size >> 8) & 0xff);
  out[3] = (char)(size & 0xff);
  return out;
}

bool TZCompress::uncompress(const void *data, std::size_t size,
                            std::vector<char> &out) {
  out.clear();
  if (size < 4) return false;
  const unsigned char *bytes = (const unsigned char *)data;
  const uLong expected       = ((uLong)bytes[0] << 24) |
                         ((uLong)bytes[1] << 16) | ((uLong)bytes[2] << 8) |
                         (uLong)bytes[3];
  if (expected == 0) return size == 4;

  out.resize(expected);
  uLongf len = expected;
  if (::uncompress((Bytef *)out.data(), &len, bytes + 4, (uLong)(size - 4)) !=
          Z_OK ||
      len != expected) {
    out.clear();
    return false;
  }
  return true;
}
