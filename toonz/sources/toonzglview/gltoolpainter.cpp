#include "toonz/gltoolpainter.h"

#include "tgl.h"
#include "tglcanvasbridge.h"
#include "tvectorgl.h"
#include "tvectorimage.h"
#include "tvectorrenderdata.h"

namespace {

// What only OpenGL has, with the state the painter's style asks for.
class GlShell final : public TToolPainter::Shell {
  // Around the old drawing code, which leaves the state as it likes.
  struct Attributes {
    explicit Attributes(TToolPainter &painter) {
      painter.canvas();  // what was drawn before is sent before
      glPushAttrib(GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_ENABLE_BIT |
                   GL_LINE_BIT | GL_STENCIL_BUFFER_BIT | GL_TEXTURE_BIT);
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    ~Attributes() { glPopAttrib(); }
  };

public:
  void drawText(TToolPainter &painter, const TPointD &pos,
                const std::string &text) override {
    Attributes attributes(painter);
    const TCanvasColor &color = painter.color();
    glColor4f(color.r, color.g, color.b, color.a);
    glLineWidth((GLfloat)painter.lineWidth());
    if (painter.stipple() == 0xFFFF)
      glDisable(GL_LINE_STIPPLE);
    else {
      glEnable(GL_LINE_STIPPLE);
      glLineStipple(painter.stippleFactor(), painter.stipple());
    }
    if (painter.isSmooth())
      glEnable(GL_LINE_SMOOTH);
    else
      glDisable(GL_LINE_SMOOTH);
    tglDrawText(pos, text);
  }

  double textWidth(const std::string &text) override {
    return tglGetTextWidth(text);
  }

  void drawImage(TToolPainter &painter, const TVectorRenderData &rd,
                 const TVectorImage *image) override {
    Attributes attributes(painter);
    tglDraw(rd, image);
  }

  void drawStroke(TToolPainter &painter, const TVectorRenderData &rd,
                  const TStroke *stroke) override {
    Attributes attributes(painter);
    tglDraw(rd, stroke);
  }
};

// Text by the box around it; the rest that only OpenGL has goes without a
// name.
class HitShell final : public TToolPainter::Shell {
public:
  void drawText(TToolPainter &painter, const TPointD &pos,
                const std::string &text) override {
    // GLUT's strokes go from 33.33 below the base line to 119.05 above it, and
    // tglDrawText() draws them at this scale
    const double scale = 0.07;
    painter.fillRect(TRectD(pos.x, pos.y - 33.33 * scale,
                            pos.x + tglGetTextWidth(text),
                            pos.y + 119.05 * scale));
  }
  double textWidth(const std::string &text) override {
    return tglGetTextWidth(text);
  }
  void drawImage(TToolPainter &, const TVectorRenderData &,
                 const TVectorImage *) override {}
  void drawStroke(TToolPainter &, const TVectorRenderData &,
                  const TStroke *) override {}
};

}  // namespace

//-----------------------------------------------------------------------------

struct TGlToolPainter::Imp {
  TLegacyGlCanvas canvas;
  GlShell shell;
  TToolPainter painter;

  explicit Imp(double devPixRatio)
      : canvas(TGlCanvas::State::Own)
      , painter(canvas.canvas(), view(devPixRatio)) {}

  TToolPainter::View view(double devPixRatio) {
    GLdouble modelview[16];
    glGetDoublev(GL_MODELVIEW_MATRIX, modelview);
    TToolPainter::View view;
    view.devPixRatio = devPixRatio;
    view.zAxis       = TPointD(modelview[8], modelview[9]);
    view.shell       = &shell;
    return view;
  }
};

TGlToolPainter::TGlToolPainter(double devPixRatio)
    : m_imp(new Imp(devPixRatio)) {}

TGlToolPainter::~TGlToolPainter() {}

TToolPainter &TGlToolPainter::painter() { return m_imp->painter; }

//-----------------------------------------------------------------------------

struct TToolHitTester::Imp {
  TCanvasHitTester canvas;
  HitShell shell;
  TToolPainter painter;

  Imp(const TCanvasIRect &deviceBounds, const TAffine &t, const TPointD &zAxis,
      const TPointD &pointer, double devPixRatio)
      : canvas(deviceBounds,
               TCanvasAffine(t.a11, t.a12, t.a13, t.a21, t.a22, t.a23),
               TCanvasPoint(pointer.x, pointer.y), 5)
      , painter(canvas, view(zAxis, devPixRatio)) {}

  TToolPainter::View view(const TPointD &zAxis, double devPixRatio) {
    TToolPainter::View view;
    view.devPixRatio = devPixRatio;
    view.zAxis       = zAxis;
    view.shell       = &shell;
    return view;
  }
};

TToolHitTester::TToolHitTester(const TCanvasIRect &deviceBounds,
                               const TAffine &toDevice, const TPointD &zAxis,
                               const TPointD &pointer, double devPixRatio)
    : m_imp(new Imp(deviceBounds, toDevice, zAxis, pointer, devPixRatio)) {}

TToolHitTester::~TToolHitTester() {}

TToolPainter &TToolHitTester::painter() { return m_imp->painter; }

int TToolHitTester::hit() const {
  m_imp->painter.canvas();  // what is still to be sent
  return m_imp->canvas.hit();
}
