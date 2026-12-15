// The writer properties of an output format (toutputproperties.h):
// getFileFormatProperties() merges the stored values into a group made
// afresh at each call, and the format settings popup may still hold the
// group it got before. Known issue 21: the replaced group was never freed;
// it is kept until the output properties go (LeakSanitizer is the leak).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tproperty.h"
#include "toutputproperties.h"

TEST(OutputFormatProperties, AGroupHeldStaysUntilThePropertiesGo) {
  TOutputProperties out;
  TPropertyGroup *first = out.getFileFormatProperties("tif");
  ASSERT_TRUE(first);
  ASSERT_GT(first->getPropertyCount(), 0);
  TEnumProperty *bpp =
      dynamic_cast<TEnumProperty *>(first->getProperty("Bits Per Pixel"));
  ASSERT_TRUE(bpp);
  bpp->setValue(L"64(RGBM)");
  TPropertyGroup *second = out.getFileFormatProperties("tif");
  ASSERT_TRUE(second);
  // a new group, with the value
  TEnumProperty *bpp2 =
      dynamic_cast<TEnumProperty *>(second->getProperty("Bits Per Pixel"));
  ASSERT_TRUE(bpp2);
  EXPECT_EQ(bpp2->getValue(), L"64(RGBM)");
  // the first still readable, as a popup holding it reads it
  EXPECT_EQ(bpp->getValue(), L"64(RGBM)");
  EXPECT_EQ(first->getPropertyCount(), second->getPropertyCount());
  for (int i = 0; i < 5; ++i) out.getFileFormatProperties("tif");
}
