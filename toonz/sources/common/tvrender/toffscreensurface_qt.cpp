// The Qt half of TOffscreenSurface (step 10c of doc/nexttoonz_core_noqt.md):
// a QOffscreenSurface with the default format, made by the factory that
// TGLView::install() puts in, and given back to the fxs by
// TGLView::qtSurface().

#include "toffscreensurface.h"
#include "tglview.h"

#include <QOffscreenSurface>
#include <QSurfaceFormat>

namespace {

class QtOffscreenSurface final : public TOffscreenSurface {
public:
  QOffscreenSurface m_surface;

  // as TRendererImp::startRendering made it before
  QtOffscreenSurface() {
    m_surface.setFormat(QSurfaceFormat::defaultFormat());
    m_surface.create();
  }
};

std::shared_ptr<TOffscreenSurface> makeQtOffscreenSurface() {
  return std::make_shared<QtOffscreenSurface>();
}

}  // namespace

void installQtOffscreenSurface() {
  TOffscreenSurface::setFactory(&makeQtOffscreenSurface);
}

QOffscreenSurface *TGLView::qtSurface(const TOffscreenSurface *surface) {
  const QtOffscreenSurface *qt =
      dynamic_cast<const QtOffscreenSurface *>(surface);
  return qt ? const_cast<QOffscreenSurface *>(&qt->m_surface) : nullptr;
}
