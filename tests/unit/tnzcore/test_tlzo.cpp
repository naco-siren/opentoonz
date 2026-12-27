// The compressed streams of .tlv files (tlzo.h): each kind of instruction, put
// together by hand from the description of the format; round trips of every
// small size and of many contents; damaged streams, which are refused or give
// something, but never touch memory outside the buffers (the sanitizer build
// watches: the buffers have exactly the size needed). Against the LZO library
// itself: tools/lzo/compare.sh.

#include <gtest/gtest.h>

#include "tlzo.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace {

typedef std::vector<uint8_t> Bytes;

std::unique_ptr<uint8_t[]> exact(const Bytes &b) {
  std::unique_ptr<uint8_t[]> p(new uint8_t[b.size()]);
  if (!b.empty()) memcpy(p.get(), b.data(), b.size());
  return p;
}

bool decompress(const Bytes &in, size_t size, Bytes &out) {
  std::unique_ptr<uint8_t[]> src = exact(in), dst(new uint8_t[size]);
  if (!tlzo::decompress(src.get(), in.size(), dst.get(), size)) return false;
  out.assign(dst.get(), dst.get() + size);
  return true;
}

Bytes compress(const Bytes &in) {
  std::unique_ptr<uint8_t[]> src = exact(in),
                             dst(new uint8_t[tlzo::compressBound(in.size())]);
  const size_t n = tlzo::compress(src.get(), in.size(), dst.get());
  EXPECT_LE(n, tlzo::compressBound(in.size()));
  return Bytes(dst.get(), dst.get() + n);
}

void append(Bytes &to, const Bytes &more) {
  to.insert(to.end(), more.begin(), more.end());
}

// what a match gives
void repeat(Bytes &out, size_t distance, size_t n) {
  ASSERT_LE(distance, out.size());
  while (n--) out.push_back(out[out.size() - distance]);
}

const Bytes kEnd = {17, 0, 0};

// A stream that begins with this many literals, all different enough
struct Stream {
  Bytes in, out;
  explicit Stream(size_t literals) {
    Bytes l;
    for (size_t i = 0; i < literals; ++i)
      l.push_back(uint8_t(i * 7 + (i >> 8) * 13 + 1));
    if (literals <= 238)
      in.push_back(uint8_t(17 + literals));
    else {
      in.push_back(0);
      size_t more = literals - 18;
      for (; more > 255; more -= 255) in.push_back(0);
      in.push_back(uint8_t(more));
    }
    append(in, l);
    append(out, l);
  }
  void expect() {
    append(in, kEnd);
    Bytes got;
    ASSERT_TRUE(decompress(in, out.size(), got));
    EXPECT_EQ(got, out);
    // one byte less or more of anything is refused
    EXPECT_FALSE(decompress(in, out.size() + 1, got));
    EXPECT_FALSE(decompress(in, out.size() - 1, got));
    for (size_t n = 0; n < in.size(); ++n)
      EXPECT_FALSE(
          decompress(Bytes(in.begin(), in.begin() + n), out.size(), got))
          << n << " bytes of it";
    in.push_back(0);
    EXPECT_FALSE(decompress(in, out.size(), got));
  }
};

Bytes someData(std::mt19937 &rng, size_t size) {
  auto below = [&rng](size_t n) { return size_t(rng() % n); };
  Bytes out;
  const size_t kinds = below(5);
  while (out.size() < size) {
    const size_t n = 1 + below(size_t(1) << below(12));
    switch (kinds == 4 ? below(4) : kinds) {
    case 0:
      for (size_t i = 0; i < n; ++i) out.push_back(uint8_t(rng()));
      break;
    case 1: {
      const uint32_t pixel = uint32_t(rng());
      for (size_t i = 0; i < 4 * n; ++i)
        out.push_back(uint8_t(pixel >> (8 * (i & 3))));
      break;
    }
    case 2:
      if (out.empty()) out.push_back(9);
      {
        const size_t distance =
            1 + below(std::min(out.size(), size_t(1) << below(18)));
        for (size_t i = 0; i < n; ++i)
          out.push_back(out[out.size() - distance]);
      }
      break;
    case 3:
      for (size_t i = 0; i < n; ++i) out.push_back(uint8_t(below(3)));
      break;
    }
  }
  out.resize(size);
  return out;
}

}  // namespace

TEST(Tlzo, EveryInstructionByHand) {
  {
    SCOPED_TRACE("nothing");
    Bytes got;
    EXPECT_TRUE(decompress(kEnd, 0, got));
    EXPECT_FALSE(decompress({}, 0, got));
  }
  for (size_t n : {1, 2, 3, 4, 18, 19, 238, 239, 273, 274, 5000}) {
    SCOPED_TRACE(std::to_string(n) + " literals");
    Stream(n).expect();
  }
  {
    SCOPED_TRACE("5 to 8 bytes, near, two literals after");
    Stream s(100);
    append(s.in, {uint8_t(128 | 2 << 5 | 3 << 2 | 2), 4, 'a',
                  'b'});  // 7 from 36 back
    repeat(s.out, 36, 7);
    append(s.out, {'a', 'b'});
    s.expect();
  }
  {
    SCOPED_TRACE("3 and 4 bytes, near; one that overlaps itself");
    Stream s(10);
    append(s.in, {uint8_t(64 | 1 << 5 | 0 << 2 | 1), 0, 'x'});  // 4 from 1 back
    repeat(s.out, 1, 4);
    s.out.push_back('x');
    append(s.in, {uint8_t(64 | 0 << 5 | 7 << 2), 0});  // 3 from 8 back
    repeat(s.out, 8, 3);
    s.expect();
  }
  {
    SCOPED_TRACE("any length up to 16 KB back; no literals, then a long run");
    Stream s(300);
    append(s.in, {32 | 5, uint8_t((299 & 63) << 2 | 3), 299 >> 6, 1, 2,
                  3});  // 7 from 300 back
    repeat(s.out, 300, 7);
    append(s.out, {1, 2, 3});
    append(s.in,
           {32, 0, 0, 9, uint8_t(3 << 2), 0});  // 33 + 510 + 9 from 4 back
    repeat(s.out, 4, 33 + 510 + 9);
    append(s.in, {2, 'l', 'o', 'n', 'g', '!'});
    append(s.out, {'l', 'o', 'n', 'g', '!'});
    s.expect();
  }
  {
    SCOPED_TRACE("from 16 to 48 KB back");
    Stream s(49151);
    append(s.in, {16 | 8 | 1, 0xfc, 0xff});  // 3 from 49151 back
    repeat(s.out, 49151, 3);
    append(s.in, {16, 40, 1 << 2, 0});  // 9 + 40 from 16385 back
    repeat(s.out, 16385, 49);
    append(s.in, {16 | 8 | 7, 0, 0});  // 9 from 32768 back
    repeat(s.out, 32768, 9);
    s.expect();
  }
  {
    SCOPED_TRACE(
        "the short ones: 3 bytes after a long run, 2 after a few literals");
    Stream s(4000);
    append(s.in,
           {uint8_t(1 << 2 | 2), 3, 'p', 'q'});  // 3 from 2049 + 12 + 1 back
    repeat(s.out, 2062, 3);
    append(s.out, {'p', 'q'});
    append(s.in, {uint8_t(3 << 2), 255});  // 2 from 1024 back
    repeat(s.out, 1024, 2);
    s.expect();
  }
}

TEST(Tlzo, WhatIsNotAStreamIsRefused) {
  Bytes got;
  // a match before there is anything, and one further back than the start
  EXPECT_FALSE(decompress({64, 0, 17, 0, 0}, 3, got));
  EXPECT_FALSE(decompress({18, 'a', 64 | 4, 0, 17, 0, 0}, 4, got));
  EXPECT_FALSE(decompress({21, 'a', 'b', 'c', 17, 4, 0, 17, 0, 0}, 6, got));
  // a length without an end, of more bytes than there could be
  Bytes zeros(100000, 0);
  EXPECT_FALSE(decompress(zeros, 1000, got));
  zeros.insert(zeros.begin(), {18, 'a', 32});
  EXPECT_FALSE(decompress(zeros, 1000, got));
  // more than there is room for
  EXPECT_FALSE(decompress({22, 1, 2, 3, 4, 5, 17, 0, 0}, 4, got));
  EXPECT_FALSE(decompress({18, 1, 32, 200, 0, 0, 17, 0, 0}, 100, got));
}

TEST(Tlzo, RoundTripsOfEverySizeAndContent) {
  std::mt19937 rng(20261227);
  for (size_t i = 0; i < 1500; ++i) {
    const size_t size = i < 700 ? i : rng() % (size_t(1) << (5 + rng() % 14));
    const Bytes data  = someData(rng, size);
    Bytes back;
    ASSERT_TRUE(decompress(compress(data), size, back))
        << "content " << i << " of " << size << " bytes";
    ASSERT_EQ(back, data) << "content " << i << " of " << size << " bytes";
  }
}

// One colour over an HD frame, and noise, which nothing makes smaller.
TEST(Tlzo, TheBestAndTheWorstCase) {
  const size_t size = 1920 * 1080 * 4;
  Bytes data(size), back;
  for (size_t i = 0; i < size; i += 4) data[i] = 255;
  Bytes packed = compress(data);
  EXPECT_LT(packed.size(), size / 250);
  EXPECT_TRUE(decompress(packed, size, back) && back == data);
  std::mt19937 rng(1);
  for (uint8_t &b : data) b = uint8_t(rng() >> 11);
  packed = compress(data);
  EXPECT_LT(packed.size(), size + size / 250);
  EXPECT_TRUE(decompress(packed, size, back) && back == data);
}

TEST(Tlzo, DamagedStreamsStayInsideTheBuffers) {
  std::mt19937 rng(7);
  size_t refused = 0, taken = 0;
  for (int i = 0; i < 400; ++i) {
    const size_t size = rng() % (size_t(1) << (4 + rng() % 11));
    const Bytes good  = compress(someData(rng, size));
    for (int j = 0; j < 50; ++j) {
      Bytes bad = good, got;
      for (size_t k = 1 + rng() % 4; k && !bad.empty(); --k) {
        const size_t at = rng() % bad.size();
        switch (rng() % 5) {
        case 0:
          bad.resize(at);
          break;
        case 1:
          bad.erase(bad.begin() + at);
          break;
        case 2:
          bad.insert(bad.begin() + at, uint8_t(rng()));
          break;
        default:
          bad[at] = uint8_t(rng());
          break;
        }
      }
      ++(decompress(bad, size, got) ? taken : refused);
    }
    // and bytes that never were a stream
    Bytes noise(rng() % 200), got;
    for (uint8_t &b : noise) b = uint8_t(rng() % (i % 2 ? 256 : 40));
    decompress(noise, size, got);
  }
  EXPECT_GT(refused, taken);
}
