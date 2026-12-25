// TZCompress (tzcompress.h, step 10f of doc/nexttoonz_core_noqt.md): the
// qCompress() format on zlib. Here: round trips and malformed input, in both
// builds and the iPad simulator; the build with Qt also checks that the
// bytes are qCompress()'s (test_tzcompress_qt.cpp).

#include <gtest/gtest.h>

#include "tzcompress.h"

#include <string>

TEST(ZCompress, RoundTrip) {
  std::string text;
  for (int i = 0; i < 5000; ++i) text += char('a' + i % 7);
  std::vector<char> packed = TZCompress::compress(text.data(), text.size());
  ASSERT_GT(packed.size(), 4u);
  EXPECT_LT(packed.size(), text.size());
  // the size, big-endian, first
  EXPECT_EQ((unsigned char)packed[2], (5000 >> 8) & 0xff);
  EXPECT_EQ((unsigned char)packed[3], 5000 & 0xff);

  std::vector<char> back;
  ASSERT_TRUE(TZCompress::uncompress(packed.data(), packed.size(), back));
  EXPECT_EQ(std::string(back.begin(), back.end()), text);

  // bytes after the stream are ignored (the cache reads past it)
  packed.resize(packed.size() + 100, 'x');
  ASSERT_TRUE(TZCompress::uncompress(packed.data(), packed.size(), back));
  EXPECT_EQ(std::string(back.begin(), back.end()), text);
}

TEST(ZCompress, NothingIsFourZeros) {
  std::vector<char> packed = TZCompress::compress("", 0);
  EXPECT_EQ(packed, std::vector<char>(4, '\0'));
  std::vector<char> back(3, 'x');
  EXPECT_TRUE(TZCompress::uncompress(packed.data(), packed.size(), back));
  EXPECT_TRUE(back.empty());
}

TEST(ZCompress, MalformedIsRefused) {
  std::vector<char> back;
  EXPECT_FALSE(TZCompress::uncompress("ab", 2, back));
  const char notZlib[] = {0, 0, 0, 10, 1, 2, 3, 4, 5, 6};
  EXPECT_FALSE(TZCompress::uncompress(notZlib, sizeof(notZlib), back));
  EXPECT_TRUE(back.empty());
}
