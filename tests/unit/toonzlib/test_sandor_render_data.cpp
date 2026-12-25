// The render data of the fxs ported from Toonz 4.6 (artContourFx, blendTzFx,
// calligraphicFx, outBorderFx).

#include "ttzpimagefx.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>

// Known issue 24: the parameters were C strings that the fxs made with
// strsave() and nothing freed. The data keeps them as text of its own now.
TEST(SandorFxRenderData, KeepsItsParametersAsTextOfItsOwn) {
  std::unique_ptr<std::string[]> args(new std::string[6]);
  args[0] = "1,2";
  args[1] = args[0];
  args[2] = "0.500000";
  args[3] = "3.000000";
  args[4] = "0.000000";
  args[5] = "1";
  TRasterFxRenderDataP data(
      new SandorFxRenderData(BlendTz, 6, args.get(), 0, 1));
  args.reset();  // the fx's own text goes, as when it returns

  const SandorFxRenderData *sandor =
      dynamic_cast<SandorFxRenderData *>(data.getPointer());
  ASSERT_TRUE(sandor);
  EXPECT_EQ(6, sandor->m_argc);
  EXPECT_STREQ("1,2", sandor->m_argv[0]);
  EXPECT_STREQ("1,2", sandor->m_argv[1]);
  EXPECT_STREQ("0.500000", sandor->m_argv[2]);
  EXPECT_STREQ("1", sandor->m_argv[5]);
  for (int i = 6; i < 12; ++i) EXPECT_EQ(nullptr, sandor->m_argv[i]);
}
