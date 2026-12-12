// The effects that draw through the text service (step 19f of
// doc/nexttoonz_core_noqt.md), in the build without Qt, which has none: the
// text, the time code and the glare with a drawn iris leave their tile
// transparent and say so once in a render. The build with Qt tests the same
// with TTextService::none() (tests/fx).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tfx.h"
#include "tmessage.h"
#include "tnotanimatableparam.h"
#include "tparamcontainer.h"
#include "traster.h"
#include "trasterfx.h"
#include "ttextservice.h"
#include "ttile.h"

#include <string>
#include <vector>

namespace {

// TRasterFx::doCompute is protected
struct DoCompute : TRasterFx {
  static void call(TRasterFx *fx, TTile &tile, double frame,
                   const TRenderSettings &ri) {
    (fx->*(&DoCompute::doCompute))(tile, frame, ri);
  }
};

std::vector<std::string> g_warnings;
void keep(const TMessage &m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}

}  // namespace

TEST(WithoutService, TextTimeCodeAndGlareDrawNothingAndSaySoOnce) {
  ASSERT_EQ(TTextService::service(), nullptr);
  g_warnings.clear();
  TMessageSink sink = setMessageSink(&keep);
  for (const char *id :
       {"STD_iwa_TextFx", "STD_iwa_TimeCodeFx", "STD_iwa_GlareFx"}) {
    SCOPED_TRACE(id);
    TRasterFxP fx = TFx::create(id);
    ASSERT_TRUE(fx);
    if (std::string(id) == "STD_iwa_GlareFx") {
      auto set = [&](const char *name, int value) {
        auto *p =
            dynamic_cast<TIntEnumParam *>(fx->getParams()->getParam(name));
        ASSERT_TRUE(p) << name;
        p->setValue(value);
      };
      set("irisMode", 2);    // a hexagon
      set("renderMode", 2);  // the iris
    }
    for (int i = 0; i < 2; ++i) {
      TRaster32P ras(64, 48);
      ras->fill(TPixel32::Red);
      TTile tile(ras);
      DoCompute::call(fx.getPointer(), tile, i, TRenderSettings());
      for (int y = 0; y < ras->getLy(); ++y)
        for (int x = 0; x < ras->getLx(); ++x)
          ASSERT_EQ(ras->pixels(y)[x], TPixel32::Transparent);
    }
  }
  setMessageSink(sink);
  EXPECT_EQ(g_warnings.size(), 3u);
}
