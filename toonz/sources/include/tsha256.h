#pragma once

// SHA-256 (FIPS 180-4), for the pixel hashes of the engine's frames
// (buffer_pixels, doc/nexttoonz_cli.md section 3; step 11d of
// doc/nexttoonz_core_noqt.md). Not for security.

#include "tcommon.h"

#include <cstddef>
#include <cstdint>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI TSha256 {
public:
  TSha256();
  void update(const void *data, std::size_t size);
  // the 32 bytes of the digest; the object may not be updated afterwards
  void finish(std::uint8_t digest[32]);
  // "sha256:" and the digest in lower-case hexadecimal, as tools/nt writes
  // its hashes
  std::string finishAsString();

private:
  std::uint32_t m_state[8];
  std::uint64_t m_length;  // bytes so far
  std::uint8_t m_block[64];
  std::size_t m_used;

  void compress(const std::uint8_t *block);
};
