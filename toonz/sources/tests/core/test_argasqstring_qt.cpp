// argAsQString() (tconvert.h) against QString::arg() itself, and withArgs()
// (ttranslatabletext.h) against a chain of arg() calls (step 17e of
// doc/nexttoonz_core_noqt.md): the history texts and messages toonzlib
// builds without Qt are the strings Qt built.

#include <gtest/gtest.h>

#include "tconvert.h"
#include "ttranslatabletext.h"

#include <QString>

#include <string>
#include <vector>

namespace {

const std::vector<std::wstring> templates = {
    L"",
    L"no placeholder",
    L"%1",
    L"%1 %2",
    L"%2 %1",
    L"%1 %1 %2",
    L"Rename Fx : %1 > %2",
    L"Toggle Autopaint Option  Palette : %1  Style#%2",
    L"%3 %2",
    L"%0 %1",
    L"%10 %9 %1",
    L"%11 %1%2",
    L"%99 %100",
    L"%L1 and %1",
    L"%L %1",
    L"%%1",
    L"100% %1",
    L"%",
    L"%L",
    L"trailing %",
    L"%a %1",
    L"日本語 %1、%2",
    L"﻿BOM %1",
    L"%1%2%3%4%5%6%7%8%9%10",
};

const std::vector<std::wstring> arguments = {
    L"", L"x", L"%1", L"%2", L"peg %1", L"%L1", L"名前", L"100%", L"﻿a",
    L"a%9b"};

}  // namespace

TEST(ArgAsQString, IsQStringArg) {
  for (const std::wstring &t : templates)
    for (const std::wstring &a : arguments) {
      const std::wstring qt = QString::fromStdWString(t)
                                  .arg(QString::fromStdWString(a))
                                  .toStdWString();
      EXPECT_EQ(argAsQString(t, a), qt)
          << QString::fromStdWString(t).toStdString() << " / "
          << QString::fromStdWString(a).toStdString();
    }
}

TEST(ArgAsQString, WithArgsIsAChainOfArg) {
  for (const std::wstring &t : templates)
    for (const std::wstring &a : arguments)
      for (const std::wstring &b : arguments) {
        const std::wstring qt = QString::fromStdWString(t)
                                    .arg(QString::fromStdWString(a))
                                    .arg(QString::fromStdWString(b))
                                    .toStdWString();
        EXPECT_EQ(withArgs(t, {a, b}), qt);
      }
}

// toStringAsQString(v, 6) is QString::number(v): the stage objects' reset
// center in the history texts (step 17e).
TEST(ArgAsQString, NumberWithSixDigits) {
  std::vector<double> values = {0.0, -0.0, 1.0, -1.0, 0.5, 1234565.0,
                                1234575.0, 0.1, 1.0 / 3, 2.0 / 3, 1e-5,
                                1.5e-5, 123456.0, 1234567.0, 999999.5,
                                9999995.0, 1e100, -2.5e-300, 12.3456789,
                                0.000123456789, 100.0, 1e6, 99999.95};
  for (int i = 1; i < 20000; ++i) values.push_back(i * 0.0125 - 37.3);
  for (int i = 1; i < 2000; ++i) values.push_back(i * 1234.5);
  for (double v : values)
    EXPECT_EQ(toStringAsQString(v, 6), QString::number(v).toStdString()) << v;
}
