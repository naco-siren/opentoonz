// Our LZO streams (core/tnzcore/trasterimage/tlzo.cpp) against the LZO
// library's, for a developer's machine: tools/lzo/compare.sh builds and runs
// it. It links the library, which is under the GPL, so the program is never
// part of a product, a package or the CMake build; this file and tlzo.cpp
// hold nothing of the library.
//
//   compare_lzo [seconds]
//
// 1. What either writes the other reads back to the same bytes: every size up
//    to 600 and random ones, contents from noise to a single colour; the
//    library's fast and its thorough compressor (lzo1x_1, lzo1x_999).
// 2. Damaged streams: both take the same ones, with the same output.
// Built with the address sanitizer; the buffers have exactly the size needed.

#include "tlzo.h"

#include <lzo/lzo1x.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

typedef std::vector<uint8_t> Bytes;

std::mt19937_64 rng(20261227);

size_t below(size_t n) { return n ? rng() % n : 0; }

// pixels of 4 bytes in runs, noise, copies of what came before, near or far
Bytes someData(size_t size) {
  Bytes out;
  const int kind = below(6);
  while (out.size() < size) {
    const size_t n = 1 + below(kind == 5 ? 3000 : 1 << below(12));
    switch (kind == 4 || kind == 5 ? below(4) : kind) {
    case 0:
      for (size_t i = 0; i < n; ++i) out.push_back(uint8_t(rng()));
      break;
    case 1: {
      const uint32_t pixel = below(2) ? 0xff : uint32_t(rng());
      for (size_t i = 0; i < n; ++i)
        for (int j = 0; j < 4; ++j) out.push_back(uint8_t(pixel >> (8 * j)));
      break;
    }
    case 2: {
      if (out.empty()) out.push_back(1);
      const size_t distance =
          1 + below(std::min(out.size(), size_t(1) << (1 + below(17))));
      for (size_t i = 0; i < n; ++i) out.push_back(out[out.size() - distance]);
      break;
    }
    case 3:
      for (size_t i = 0; i < n; ++i) out.push_back(uint8_t(below(3)));
      break;
    }
  }
  out.resize(size);
  return out;
}

// a buffer of exactly this size, for the sanitizer
std::unique_ptr<uint8_t[]> exact(const Bytes &b) {
  std::unique_ptr<uint8_t[]> p(new uint8_t[b.size()]);
  if (!b.empty()) memcpy(p.get(), b.data(), b.size());
  return p;
}

Bytes ourCompress(const Bytes &in) {
  std::unique_ptr<uint8_t[]> src = exact(in),
                             dst(new uint8_t[tlzo::compressBound(in.size())]);
  const size_t n = tlzo::compress(src.get(), in.size(), dst.get());
  return Bytes(dst.get(), dst.get() + n);
}

Bytes theirCompress(const Bytes &in, bool thorough) {
  Bytes out(in.size() + in.size() / 16 + 64 + 3);
  std::vector<lzo_align_t> work(
      (std::max<size_t>(LZO1X_1_MEM_COMPRESS, LZO1X_999_MEM_COMPRESS)) /
          sizeof(lzo_align_t) +
      1);
  lzo_uint n = out.size();
  (thorough ? lzo1x_999_compress : lzo1x_1_compress)(
      in.data(), in.size(), out.data(), &n, work.data());
  out.resize(n);
  return out;
}

bool ourDecompress(const Bytes &in, size_t size, Bytes &out) {
  std::unique_ptr<uint8_t[]> src = exact(in), dst(new uint8_t[size]);
  if (!tlzo::decompress(src.get(), in.size(), dst.get(), size)) return false;
  out.assign(dst.get(), dst.get() + size);
  return true;
}

bool theirDecompress(const Bytes &in, size_t size, Bytes &out) {
  out.assign(size + 1, 0);
  lzo_uint n = size;
  const int rc =
      lzo1x_decompress_safe(in.data(), in.size(), out.data(), &n, nullptr);
  out.resize(size);
  return rc == LZO_E_OK && n == size;
}

[[noreturn]] void failed(const char *what, const Bytes &data) {
  FILE *f = fopen("failed.bin", "wb");
  fwrite(data.data(), 1, data.size(), f);
  fclose(f);
  printf("FAILED: %s (%zu bytes, in failed.bin)\n", what, data.size());
  exit(1);
}

}  // namespace

int main(int argc, char *argv[]) {
  const double seconds = argc > 1 ? atof(argv[1]) : 20;
  if (lzo_init() != LZO_E_OK) return 2;
  printf("the library: LZO %s\n", lzo_version_string());
  const auto start = std::chrono::steady_clock::now();
  size_t rounds = 0, damaged = 0, taken = 0, in = 0, ours = 0, theirs = 0;
  do {
    const size_t size =
        rounds <= 600 ? rounds : below(size_t(1) << (4 + below(15)));
    const Bytes data = someData(size);
    const Bytes a = ourCompress(data), b = theirCompress(data, false),
                c = theirCompress(data, true);
    if (a.size() > tlzo::compressBound(size))
      failed("longer than the bound", data);
    Bytes out;
    if (!theirDecompress(a, size, out) || out != data)
      failed("the library does not read ours", data);
    for (const Bytes *s : {&a, &b, &c})
      if (!ourDecompress(*s, size, out) || out != data)
        failed("we do not read one", *s);
    in += size, ours += a.size(), theirs += b.size();
    for (int i = 0; i < 30; ++i) {
      Bytes bad       = i % 3 == 0 ? a : i % 3 == 1 ? b : c;
      size_t expected = size;
      for (size_t k = 1 + below(3); k && !bad.empty(); --k) switch (below(6)) {
        case 0:
          bad.resize(below(bad.size() + 1));
          break;
        case 1:
          bad.erase(bad.begin() + below(bad.size()));
          break;
        case 2:
          bad.insert(bad.begin() + below(bad.size()), uint8_t(rng()));
          break;
        case 3:
          expected =
              below(2) ? size + below(9) : size - std::min(size, below(9));
          break;
        default:
          bad[below(std::min<size_t>(bad.size(), below(2) ? 40 : bad.size()))] =
              uint8_t(rng());
          break;
        }
      Bytes x, y;
      const bool we   = ourDecompress(bad, expected, x),
                 they = theirDecompress(bad, expected, y);
      if (we != they)
        failed(we ? "we take what the library refuses"
                  : "we refuse what the library takes",
               bad);
      if (we && x != y) failed("another output for a damaged stream", bad);
      ++damaged, taken += we;
    }
    ++rounds;
  } while (rounds <= 600 || std::chrono::duration<double>(
                                std::chrono::steady_clock::now() - start)
                                    .count() < seconds);
  printf(
      "%zu contents of %zu MB read both ways; ours %.1f%% of the library's "
      "size\n",
      rounds, in >> 20, 100.0 * ours / theirs);
  printf("%zu damaged streams, %zu still valid: the same answer for each\n",
         damaged, taken);
}
