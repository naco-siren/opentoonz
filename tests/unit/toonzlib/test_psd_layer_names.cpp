// psd layer names in Shift-JIS without Qt (decision Q14-C of
// doc/nexttoonz_core_noqt.md): the build without Qt encodes a layer's name
// through iconv's Code Page 932 (psdLayerNameWithIconv), the build with Qt
// as before with QTextCodec's "SJIS". The two must give the same bytes for
// every character of the Basic Multilingual Plane where Qt uses its own
// codec (NEXTTOONZ_PRINT_DIFFERENCES=1 lists those that do not).

#include <gtest/gtest.h>

#include "../../../toonz/sources/image/psd/tiio_psd.h"
#include "tconvert.h"

#include <QByteArray>
#include <QString>
#include <QTextCodec>

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string hex(const std::string &bytes) {
  std::string out;
  char buf[4];
  for (unsigned char c : bytes) {
    std::snprintf(buf, sizeof buf, "%02x", c);
    out += buf;
  }
  return out;
}

}  // namespace

TEST(PsdLayerNames, CodePage932AgainstQtsShiftJis) {
  QTextCodec *sjis = QTextCodec::codecForName("SJIS");
  ASSERT_NE(sjis, nullptr);
  std::vector<std::string> differences;
  int same = 0;
  for (unsigned int u = 1; u < 0x10000; ++u) {
    if (u >= 0xd800 && u < 0xe000) continue;  // surrogates
    const QString one = QString(QChar(ushort(u)));
    const std::string utf8 = one.toStdString();
    const std::string qt   = sjis->fromUnicode(one).toStdString();
    const std::string cp   = psdLayerNameWithIconv(utf8);
    if (qt == cp) {
      ++same;
      continue;
    }
    char line[64];
    std::snprintf(line, sizeof line, "U+%04X qt %s cp932 %s", u,
                  hex(qt).c_str(), hex(cp).c_str());
    differences.push_back(line);
  }
  if (std::getenv("NEXTTOONZ_PRINT_DIFFERENCES"))
    for (const std::string &d : differences) std::printf("%s\n", d.c_str());
  std::printf("same %d, different %d\n", same, (int)differences.size());
#ifdef LINUX
  // Linux distributions build Qt with ICU, whose "SJIS" is not Qt's own
  // codec (macOS, Windows): 2411 characters differ there (known issue 85).
  // The encoder reproduces Qt's own; this only reports.
#else
  EXPECT_EQ(differences.size(), 0u) << differences.front();
#endif
  // ASCII is the same
  for (unsigned int u = 0x20; u < 0x7f; ++u) {
    std::string a(1, char(u));
    EXPECT_EQ(psdLayerNameWithIconv(a), a) << u;
  }
}

// The other way (step 17e): a layer's name in the file, Shift-JIS bytes,
// decoded as the build without Qt names the level (txshsimplelevel.cpp,
// fromShiftJis), against Qt's "SJIS" codec on every one- and two-byte
// sequence, and on a few longer ones (a lead byte at the end, invalid trail
// bytes). The build with Qt decodes with QTextCodec itself.
TEST(PsdLayerNames, DecodedAsQtsShiftJis) {
  QTextCodec *codec = QTextCodec::codecForName("SJIS");
  ASSERT_TRUE(codec);
  std::vector<std::string> inputs;
  for (int a = 0; a < 256; ++a) {
    inputs.push_back(std::string(1, char(a)));
    for (int b = 0; b < 256; ++b) inputs.push_back({char(a), char(b)});
  }
  inputs.push_back("abc\x81");
  inputs.push_back("\x82\xa0\x82\xa2x\x83");
  inputs.push_back("\x81\x7f\x81\x80");
  inputs.push_back("\xa0\x80\xfd\xfe\xff");
  int differences = 0;
  for (const std::string &in : inputs) {
    const std::wstring qt =
        codec->toUnicode(QByteArray(in.data(), int(in.size())))
            .toStdWString();
    const std::wstring ours = fromShiftJisAsQString(in);
    if (ours != qt && ++differences <= 20) {
      std::string hex;
      for (unsigned char c : in) {
        char h[4];
        std::snprintf(h, sizeof h, "%02x", c);
        hex += h;
      }
      std::ostringstream line;
      line << hex << ": ours U+" << std::hex
           << (ours.empty() ? 0 : (int)ours[0]) << "... qt U+"
           << (qt.empty() ? 0 : (int)qt[0]) << " (sizes " << std::dec
           << ours.size() << ", " << qt.size() << ")";
#ifdef LINUX
      std::printf("%s\n", line.str().c_str());  // reported only (below)
#else
      ADD_FAILURE() << line.str();
#endif
    }
  }
  std::printf("different %d\n", differences);
#ifdef LINUX
  // ICU's "SJIS" there (known issue 85): fromShiftJisAsQString is Qt's own
  // codec; the build with Qt keeps ICU's (fromShiftJis). This only reports.
#else
  EXPECT_EQ(differences, 0);
#endif
}

// What the build with Qt decodes with (fromShiftJis, after the Linux run of
// step 17f): QTextCodec's "SJIS" itself, on every platform.
TEST(PsdLayerNames, DecodedWithQTextCodecInTheBuildWithQt) {
  QTextCodec *codec = QTextCodec::codecForName("SJIS");
  ASSERT_TRUE(codec);
  int differences = 0;
  for (int a = 1; a < 256; ++a)
    for (int b = 0; b < 256; ++b) {
      const std::string in = b ? std::string{char(a), char(b)}
                               : std::string(1, char(a));
      if (fromShiftJis(in) != codec->toUnicode(in.c_str()).toStdWString())
        ++differences;
    }
  EXPECT_EQ(differences, 0);
}
