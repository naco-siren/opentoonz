#pragma once

#ifndef TOOLPAINTER_H
#define TOOLPAINTER_H

// What the tools draw their handles, cursors and selections with (step 7 of
// doc/nexttoonz_phase3_canvas.md): a thin layer over a TCanvas that
// remembers the colour and the line, as the tools' code is written to
// expect, and knows the shapes they are made of. The same code draws on the
// screen and, on a TCanvasHitTester, finds the handle under the pointer.

#include "canvas/tcanvas.h"
#include "tgeometry.h"
#include "tpixel.h"
#include "traster.h"
#include "ttoonzimage.h"

#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TStroke;
class TVectorImage;
class TVectorRenderData;

//! Draws on a canvas, in the coordinates of the tool.
/*!
  The style (colour, width, dashes, smoothing, contrast) holds until it is
  changed; save() and restore() are about the transform only, saveStyle()
  and restoreStyle() about the style only. At first: black, solid lines of
  one device pixel, not smooth.

  Lines are gathered and sent to the canvas together, when something
  changes; canvas() sends what there is before it gives the canvas away.
*/
class DVAPI TToolPainter {
public:
  //! What the shell lends, because the canvas has nothing of it.
  class DVAPI Shell {
  public:
    virtual ~Shell() {}
    //! Text (question Q2 of the design), with the base line starting at
    //! \p pos, in the painter's coordinates and style; capitals are 7 units
    //! high.
    virtual void drawText(TToolPainter &painter, const TPointD &pos,
                          const std::string &text)    = 0;
    virtual double textWidth(const std::string &text) = 0;
    //! An image or a stroke with a style no canvas draws
    //! (tcanvasCanDraw()): left out, unless the shell knows better.
    virtual void drawImage(TToolPainter &, const TVectorRenderData &,
                           const TVectorImage *) {}
    virtual void drawStroke(TToolPainter &, const TVectorRenderData &,
                            const TStroke *) {}
  };

  struct View {
    double devPixRatio = 1;
    //! Where one unit of depth goes, in the coordinates drawing starts
    //! from: not zero in the 3D view only.
    TPointD zAxis;
    Shell *shell = nullptr;  //!< None: no text is drawn.
  };

  explicit TToolPainter(TCanvas &canvas);
  TToolPainter(TCanvas &canvas, const View &view);
  ~TToolPainter();
  TToolPainter(const TToolPainter &)            = delete;
  TToolPainter &operator=(const TToolPainter &) = delete;

  //! For what the painter has no words for.
  TCanvas &canvas();

  double devPixRatio() const { return m_view.devPixRatio; }
  //! The size of a device pixel in the present coordinates, and its square
  //! (what tglGetPixelSize2() gave).
  double pixelSize() const;
  double pixelSize2() const;
  //! From the present coordinates to the visible area's, which go from -1 to
  //! 1 across it and up it.
  TAffine toVisibleArea() const;
  //! What a unit of depth looks like in the present coordinates: (0, 0) but
  //! in the 3D view.
  TPointD depth() const;

  // Transform

  void save();
  void restore();
  void concat(const TAffine &aff);
  void translate(double x, double y);
  void translate(const TPointD &p) { translate(p.x, p.y); }
  void scale(double sx, double sy);
  void scale(double s) { scale(s, s); }
  void rotate(double degrees);
  //! To the device's own pixels.
  void resetTransform();

  // Style

  void setColor(const TPixel32 &color);
  void setColor(const TPixelD &color);
  void setColor(double r, double g, double b, double a = 1);
  void setColor(const double rgb[3]) { setColor(rgb[0], rgb[1], rgb[2]); }
  const TCanvasColor &color() const { return m_style.color; }
  //! In device pixels.
  void setLineWidth(double width);
  double lineWidth() const { return m_style.lineWidth; }
  void setPointSize(double size);
  //! Dashes as OpenGL has them: 16 bits of \p factor pixels each.
  void setStipple(unsigned short stipple, int factor = 1);
  unsigned short stipple() const { return m_style.stipple; }
  int stippleFactor() const { return m_style.stippleFactor; }
  void setSolid() { setStipple(0xFFFF); }
  void setSmooth(bool on);
  bool isSmooth() const { return m_style.smooth; }
  //! Against what is there: see TCanvasBlend::Contrast.
  void setContrast(bool on);

  void saveStyle();
  void restoreStyle();

  // Names: what is drawn between the two is the handle \p id

  void pushId(int id);
  void popId();

  // Shapes

  void drawSegment(const TPointD &a, const TPointD &b);
  //! A line around it, as many-sided as its size on the screen asks for.
  void drawCircle(const TPointD &center, double radius);
  void drawDisk(const TPointD &center, double radius);
  void drawRect(const TRectD &rect);
  void drawRect(double x0, double y0, double x1, double y1) {
    drawRect(TRectD(x0, y0, x1, y1));
  }
  void fillRect(const TRectD &rect);
  void fillRect(double x0, double y0, double x1, double y1) {
    fillRect(TRectD(x0, y0, x1, y1));
  }
  void drawPolyline(const std::vector<TPointD> &points);
  //! The middle line of a stroke, or of a part of it, cut finely enough for
  //! \p pixelSize.
  void drawStrokeCenterline(const TStroke &stroke, double pixelSize,
                            double from = 0, double to = 1);

  void drawText(const TPointD &pos, const std::string &text);
  void drawText(const TPointD &pos, const std::wstring &text);
  double textWidth(const std::string &text) const;

  //! One pixel of \p image to one of the device, with its bottom left corner
  //! \p offset device pixels from where \p anchor is; nothing if \p anchor
  //! is out of sight.
  void drawPixels(const TPointD &anchor, const TPointD &offset,
                  const TCanvasImage &image);

  // Pictures of a level

  void drawImage(const TVectorRenderData &rd, const TVectorImage *image);
  void drawStroke(const TVectorRenderData &rd, const TStroke *stroke);
  //! With its centre where \p aff puts (0, 0), a pixel to a unit.
  void drawRaster(const TAffine &aff, const TRasterP &raster,
                  bool premultiplied = true);
  //! The same for a colour mapped one: what is in its savebox.
  void drawRaster(const TAffine &aff, const TToonzImageP &image);

  // Anything else, vertex by vertex. The colour may change on the way.

  enum Shape {
    Points,
    Lines,
    LineStrip,
    LineLoop,
    Triangles,
    TriangleStrip,
    TriangleFan,
    Quads,
    QuadStrip,
    Polygon  //!< A convex one.
  };
  void begin(Shape shape);
  void vertex(double x, double y);
  void vertex(const TPointD &p) { vertex(p.x, p.y); }
  void end();

private:
  struct Style {
    TCanvasColor color;
    double lineWidth       = 1;
    double pointSize       = 1;
    unsigned short stipple = 0xFFFF;
    int stippleFactor      = 1;
    bool smooth            = false;
    bool contrast          = false;
  };

  TCanvas &m_canvas;
  View m_view;
  Style m_style;
  std::vector<Style> m_styles;
  int m_saved = 0;

  TCanvasPath m_lines, m_points;  // not sent yet

  Shape m_shape = Lines;
  std::vector<TCanvasPoint> m_vertices;
  std::vector<TCanvasColor> m_colors;

  void flush();
  TCanvasPaint paint() const;
  TCanvasPen pen() const;
  void endLines();
  void endMesh();
};

//! save() until the end of the block.
class TToolPainterSaver {
  TToolPainter &m_painter;

public:
  explicit TToolPainterSaver(TToolPainter &painter) : m_painter(painter) {
    m_painter.save();
  }
  ~TToolPainterSaver() { m_painter.restore(); }
  TToolPainterSaver(const TToolPainterSaver &)            = delete;
  TToolPainterSaver &operator=(const TToolPainterSaver &) = delete;
};

#endif  // TOOLPAINTER_H
