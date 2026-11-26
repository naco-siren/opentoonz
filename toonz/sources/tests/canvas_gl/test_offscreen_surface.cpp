// The Qt offscreen surface behind TOffscreenSurface (step 10c of
// doc/nexttoonz_core_noqt.md): TGLView::install() puts in the factory, which
// makes a created QOffscreenSurface with the default format, as
// TRendererImp::startRendering made it before; TGLView::qtSurface() gives it
// back, and an OpenGL context can be made current on it, as plasticDeformerFx
// and iwa_FlowPaintBrushFx do on their render threads.

#include <gtest/gtest.h>

#include "tglview.h"
#include "toffscreensurface.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSurfaceFormat>

#include <thread>

namespace {
class OtherSurface final : public TOffscreenSurface {};
}  // namespace

TEST(OffscreenSurfaceQt, InstallPutsInTheQtFactory) {
  TGLView::install();
  std::shared_ptr<TOffscreenSurface> surface = TOffscreenSurface::create();
  ASSERT_TRUE(surface);

  QOffscreenSurface *qt = TGLView::qtSurface(surface.get());
  ASSERT_TRUE(qt);
  EXPECT_TRUE(qt->isValid());
  EXPECT_EQ(qt->requestedFormat(), QSurfaceFormat::defaultFormat());
}

TEST(OffscreenSurfaceQt, OnlyItsOwnSurfacesAreQt) {
  EXPECT_EQ(TGLView::qtSurface(nullptr), nullptr);
  OtherSurface other;
  EXPECT_EQ(TGLView::qtSurface(&other), nullptr);
}

// Made on the main thread, made current on another, as by the fxs.
TEST(OffscreenSurfaceQt, AContextOnARenderThreadCanUseIt) {
  TGLView::install();
  std::shared_ptr<TOffscreenSurface> surface = TOffscreenSurface::create();
  QOffscreenSurface *qt = TGLView::qtSurface(surface.get());
  ASSERT_TRUE(qt);

  bool madeCurrent = false;
  std::thread renderThread([&] {
    QOpenGLContext context;
    context.setFormat(QSurfaceFormat::defaultFormat());
    if (!context.create()) return;
    madeCurrent = context.makeCurrent(qt);
    if (madeCurrent) context.doneCurrent();
  });
  renderThread.join();
  EXPECT_TRUE(madeCurrent);
}
