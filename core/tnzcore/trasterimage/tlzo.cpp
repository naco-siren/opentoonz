// See tlzo.h for what this was written from.
//
// The stream is a row of instructions. Each copies bytes from the output
// written so far (a match: how far back, how many) and may carry up to three
// literals, bytes copied from the stream, after it; longer runs of literals
// have an instruction of their own. By their first byte:
//
//   0000LLLL  after an instruction without literals: 3 + L literals, L > 0;
//             0: 18 and what the bytes that follow add
//   0000DDSS  otherwise, with one byte H: after 1 to 3 literals 2 bytes from
//             (H << 2) + D + 1 back; after a longer run 3 bytes from
//             (H << 2) + D + 2049 back
//   0001HLLL  2 + L bytes (0: 9 and what follows adds) from
//             16384 + (H << 14) + D back; just 16384 is the end
//   001LLLLL  2 + L bytes (0: 33 and ...) from D + 1 back
//   01LDDDSS  3 + L bytes, with one byte H, from (H << 3) + D + 1 back
//   1LLDDDSS  5 + L bytes, likewise
//
// S is the number of literals carried. In the two with a long D it is in the
// two bytes D << 2 | S, low byte first, after those of the length. A length
// goes on in bytes of 0, 255 each, and a last one that is not 0. Only the
// first byte of a stream differs: from 18 on it stands for (byte - 17)
// literals.

#include "tlzo.h"

#include <cstring>
#include <vector>

namespace {

typedef uint8_t Byte;

// ---- decompression

class Reader {
  const Byte *m_in, *const m_inEnd;
  Byte *const m_out, *m_to, *const m_outEnd;

  size_t inLeft() const { return m_inEnd - m_in; }
  size_t outLeft() const { return m_outEnd - m_to; }

  // the rest of a length whose bits in the instruction were all 0
  bool longLength(size_t &length) {
    for (;;) {
      if (m_in == m_inEnd) return false;
      const Byte b = *m_in++;
      if (b) {
        length += b;
        return true;
      }
      length += 255;
      if (length > outLeft()) return false;
    }
  }

  bool literals(size_t n) {
    if (n > inLeft() || n > outLeft()) return false;
    if (n <= 16 && inLeft() >= 16 && outLeft() >= 16)
      memcpy(m_to, m_in, 16);  // (what is too much is written over)
    else
      memcpy(m_to, m_in, n);
    m_in += n;
    m_to += n;
    return true;
  }

  bool match(size_t distance, size_t n) {
    if (distance > size_t(m_to - m_out) || n > outLeft()) return false;
    const Byte *from = m_to - distance;
    if (n <= 16 && distance >= 8 && outLeft() >= 16) {
      memcpy(m_to, from, 8);
      memcpy(m_to + 8, from + 8, 8);
      m_to += n;
      return true;
    }
    // The two may overlap: the bytes from there repeat, and there are more
    // of them after each copy.
    while (n > distance) {
      memcpy(m_to, from, distance);
      m_to += distance;
      n -= distance;
      distance += distance;
    }
    memcpy(m_to, from, n);
    m_to += n;
    return true;
  }

public:
  Reader(const Byte *src, size_t size, Byte *dst, size_t dstSize)
      : m_in(src)
      , m_inEnd(src + size)
      , m_out(dst)
      , m_to(dst)
      , m_outEnd(dst + dstSize) {}

  bool run() {
    // the literals of the instruction before: 0 to 3, or 4 for a long run
    unsigned state = 0;
    if (m_in != m_inEnd && *m_in > 17) {
      const size_t n = *m_in++ - 17;
      if (!literals(n)) return false;
      state = n < 4 ? unsigned(n) : 4;
    }
    for (;;) {
      if (m_in == m_inEnd) return false;
      const unsigned op = *m_in++;
      size_t length, distance;
      if (op >= 64) {
        if (m_in == m_inEnd) return false;
        distance = (size_t(*m_in++) << 3) + ((op >> 2) & 7) + 1;
        length   = op >= 128 ? 5 + ((op >> 5) & 3) : 3 + ((op >> 5) & 1);
        state    = op & 3;
      } else if (op >= 16) {
        const unsigned mask = op >= 32 ? 31 : 7;
        length              = 2 + (op & mask);
        if (!(op & mask)) {
          length += mask;
          if (!longLength(length)) return false;
        }
        if (inLeft() < 2) return false;
        const unsigned word = m_in[0] | (unsigned(m_in[1]) << 8);
        m_in += 2;
        distance = word >> 2;
        state    = word & 3;
        if (op >= 32)
          distance += 1;
        else {
          distance += 16384 + (size_t(op & 8) << 11);
          if (distance == 16384) return m_in == m_inEnd && m_to == m_outEnd;
        }
      } else if (state == 0) {
        length = 3 + op;
        if (!op) {
          length += 15;
          if (!longLength(length)) return false;
        }
        if (!literals(length)) return false;
        state = 4;
        continue;
      } else {
        if (m_in == m_inEnd) return false;
        distance = (size_t(*m_in++) << 2) + (op >> 2) + (state == 4 ? 2049 : 1);
        length   = state == 4 ? 3 : 2;
        state    = op & 3;
      }
      if (!match(distance, length) || (state && !literals(state))) return false;
    }
  }
};

// ---- compression

// Matches are looked for with a table that keeps, for each hash of four
// bytes, where they were last seen; the first that is found is taken.

const unsigned kTableBits = 14;
// (one less than the format has: the kernel reads that one as something else)
const size_t kFarthest = 49150;

inline uint32_t load4(const Byte *p) {  // the same number on every platform
  return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

inline uint32_t hashOf(uint32_t v) {
  return (v * 2654435761u) >> (32 - kTableBits);
}

// how many bytes from a and b on are the same, b the later one
size_t sameBytes(const Byte *a, const Byte *b, const Byte *end) {
  const Byte *const start = b;
  while (end - b >= 8 && !memcmp(a, b, 8)) a += 8, b += 8;
  while (b != end && *a == *b) ++a, ++b;
  return b - start;
}

class Writer {
  Byte *const m_begin, *m_to;
  Byte *m_carrier;  // the byte of the last instruction with the S bits

  void longLength(size_t more) {  // more > 0
    for (; more > 255; more -= 255) *m_to++ = 0;
    *m_to++ = Byte(more);
  }

public:
  Writer(Byte *dst) : m_begin(dst), m_to(dst), m_carrier(nullptr) {}

  void literals(const Byte *from, size_t n) {
    if (!n) return;
    if (m_to == m_begin && n <= 238)
      *m_to++ = Byte(17 + n);
    else if (m_carrier && n < 4)
      *m_carrier |= Byte(n);
    else if (n <= 18)
      *m_to++ = Byte(n - 3);
    else {
      *m_to++ = 0;
      longLength(n - 18);
    }
    memcpy(m_to, from, n);
    m_to += n;
  }

  void match(size_t distance, size_t n) {  // n > 2
    if (n <= 8 && distance <= 2048) {
      const size_t d = distance - 1;
      m_carrier      = m_to;
      *m_to++        = Byte((n <= 4 ? 64 | (n - 3) << 5 : 128 | (n - 5) << 5) |
                            (d & 7) << 2);
      *m_to++        = Byte(d >> 3);
      return;
    }
    const bool near   = distance <= 16384;
    const size_t d    = near ? distance - 1 : distance - 16384;
    const size_t mask = near ? 31 : 7;
    const Byte op     = near ? Byte(32) : Byte(16 | (d >> 14) << 3);
    if (n - 2 <= mask)
      *m_to++ = Byte(op | (n - 2));
    else {
      *m_to++ = op;
      longLength(n - 2 - mask);
    }
    m_carrier = m_to;
    *m_to++   = Byte((d & 63) << 2);
    *m_to++   = Byte((d >> 6) & 255);
  }

  size_t finish() {
    *m_to++ = 17;
    *m_to++ = 0;
    *m_to++ = 0;
    return m_to - m_begin;
  }
};

}  // namespace

//------------------------------------------------------------------------------

size_t tlzo::compressBound(size_t size) {
  // a match never takes more than it stands for; a run of literals takes
  // one byte in 255 more, the first few and the end some
  return size + size / 255 + 32;
}

size_t tlzo::compress(const uint8_t *src, size_t size, uint8_t *dst) {
  if (uint64_t(size) > 0xffffffffu) return 0;
  Writer out(dst);
  const Byte *const end = src + size;
  const Byte *done      = src;  // what is written ends here
  if (size > 8) {
    std::vector<uint32_t> table(size_t(1) << kTableBits, 0);
    const Byte *const last = end - 4;
    const Byte *p          = src + 1;  // (0 in the table is the first byte)
    while (p <= last) {
      const uint32_t v = load4(p);
      uint32_t &slot   = table[hashOf(v)];
      const Byte *q    = src + slot;
      slot             = uint32_t(p - src);
      if (size_t(p - q) > kFarthest || load4(q) != v) {
        p += 1 + ((p - done) >> 5);  // the longer in vain, the faster
        continue;
      }
      size_t n = 4 + sameBytes(q + 4, p + 4, end);
      while (p != done && q != src && p[-1] == q[-1]) --p, --q, ++n;
      out.literals(done, p - done);
      out.match(p - q, n);
      p += n;
      done = p;
      if (p <= last) table[hashOf(load4(p - 2))] = uint32_t(p - 2 - src);
    }
  }
  out.literals(done, end - done);
  return out.finish();
}

bool tlzo::decompress(const uint8_t *src, size_t size, uint8_t *dst,
                      size_t dstSize) {
  return Reader(src, size, dst, dstSize).run();
}
