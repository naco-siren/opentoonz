// The offscreen surface's factory (toffscreensurface.h, step 10c of
// doc/nexttoonz_core_noqt.md): nothing is made until a factory is installed,
// what it makes is handed on, and removing it puts back "nothing". The Qt
// factory that TGLView::install() puts in is tested with the OpenGL canvas
// (tests/unit/tnzglcanvas/test_offscreen_surface.cpp).

#include <gtest/gtest.h>

#include "toffscreensurface.h"

namespace {

int g_made = 0;

class FakeSurface final : public TOffscreenSurface {};

std::shared_ptr<TOffscreenSurface> makeFake() {
  ++g_made;
  return std::make_shared<FakeSurface>();
}

}  // namespace

TEST(OffscreenSurface, NothingIsMadeWithoutAFactory) {
  TOffscreenSurface::setFactory(nullptr);
  EXPECT_FALSE(TOffscreenSurface::create());
}

TEST(OffscreenSurface, TheInstalledFactoryMakesEachOne) {
  g_made = 0;
  TOffscreenSurface::setFactory(&makeFake);
  std::shared_ptr<TOffscreenSurface> a = TOffscreenSurface::create();
  std::shared_ptr<TOffscreenSurface> b = TOffscreenSurface::create();
  EXPECT_EQ(g_made, 2);
  ASSERT_TRUE(a);
  ASSERT_TRUE(b);
  EXPECT_NE(a, b);
  EXPECT_TRUE(dynamic_cast<FakeSurface *>(a.get()));

  TOffscreenSurface::setFactory(nullptr);
  EXPECT_FALSE(TOffscreenSurface::create());
  EXPECT_EQ(g_made, 2);
}
