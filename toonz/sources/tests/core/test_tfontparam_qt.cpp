// TFontParam and TToneCurveParam after step 10g of
// doc/nexttoonz_core_noqt.md. The default font is QFont().toString() in the
// build with Qt, as before (the provider tnotanimatableparam_qt.cpp installs
// when tnzbase loads), and an empty description without a provider; what a
// font parameter saves and loads is its string, unchanged. The tone curve
// gives the same points through its QList and std::vector members.

#include <gtest/gtest.h>

#include "tnotanimatableparam.h"
#include "ttonecurveparam.h"

#include <QFont>
#include <QList>

TEST(FontParamQt, DefaultIsQFontsAsBefore) {
  TFontParam param;
  EXPECT_EQ(param.getValue(), QFont().toString().toStdWString());
  EXPECT_EQ(param.getDefaultValue(), QFont().toString().toStdWString());
}

TEST(FontParamQt, WithoutAProviderTheDefaultIsEmpty) {
  TFontParam::setDefaultFontProvider(nullptr);
  EXPECT_EQ(TFontParam().getValue(), std::wstring());
  // put back the one of the Qt side, for the other tests of this process
  TFontParam::setDefaultFontProvider(
      [] { return QFont().toString().toStdWString(); });
  EXPECT_EQ(TFontParam().getValue(), QFont().toString().toStdWString());
}

TEST(ToneCurveParamQt, QListAndVectorAgree) {
  TToneCurveParam curve;
  QList<TPointD> asList = curve.getValue(0);
  std::vector<TPointD> asVector = curve.getPoints(0);
  ASSERT_EQ(size_t(asList.size()), asVector.size());
  ASSERT_GT(asVector.size(), 3u);
  for (size_t i = 0; i < asVector.size(); ++i)
    EXPECT_EQ(asList[int(i)], asVector[i]);

  // move the second control point, through each interface in turn
  asVector[3].y += 10;
  curve.setPoints(5, asVector);
  EXPECT_EQ(curve.getValue(5)[3], asVector[3]);
  asList = curve.getValue(5);
  asList[3].y += 5;
  curve.setValue(5, asList);
  EXPECT_EQ(curve.getPoints(5)[3], asList[3]);
}
