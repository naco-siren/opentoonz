// TZCompress against qCompress()/qUncompress(), which it replaced in the fx
// cache (step 10f of doc/nexttoonz_core_noqt.md): the same bytes for every
// level, and each reads what the other wrote, so cells saved before the step
// load after it.

#include <gtest/gtest.h>

#include "tzcompress.h"

#include <QByteArray>

#include <random>

namespace {

std::vector<char> sample(size_t size, unsigned seed) {
  std::mt19937 rng(seed);
  std::vector<char> data(size);
  // runs of a few values compress; random bytes do not: both kinds
  for (size_t i = 0; i < size; ++i)
    data[i] = (i / 37) % 2 ? char(rng() % 4) : char(rng());
  return data;
}

}  // namespace

TEST(ZCompressQt, SameBytesAsQCompress) {
  for (size_t size : {1u, 3u, 100u, 4096u, 64u * 64u * 4u, 100000u})
    for (int level : {-1, 0, 1, 6, 9}) {
      std::vector<char> data = sample(size, unsigned(size) + level);
      QByteArray qt = qCompress((const uchar *)data.data(), int(size), level);
      std::vector<char> ours = TZCompress::compress(data.data(), size, level);
      ASSERT_EQ(ours.size(), size_t(qt.size())) << size << " " << level;
      EXPECT_TRUE(std::equal(ours.begin(), ours.end(), qt.constData()))
          << size << " " << level;
    }
  EXPECT_EQ(TZCompress::compress("", 0).size(), size_t(qCompress(QByteArray()).size()));
}

TEST(ZCompressQt, EachReadsTheOther) {
  std::vector<char> data = sample(64 * 64 * 4, 7);
  QByteArray qt = qCompress((const uchar *)data.data(), int(data.size()));
  std::vector<char> back;
  ASSERT_TRUE(TZCompress::uncompress(qt.constData(), qt.size(), back));
  EXPECT_EQ(back, data);

  std::vector<char> ours = TZCompress::compress(data.data(), data.size());
  QByteArray qtBack =
      qUncompress((const uchar *)ours.data(), int(ours.size()));
  ASSERT_EQ(size_t(qtBack.size()), data.size());
  EXPECT_TRUE(std::equal(data.begin(), data.end(), qtBack.constData()));
}
