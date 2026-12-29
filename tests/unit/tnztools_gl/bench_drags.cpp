// How long a frame of the viewer takes while something is dragged, at the
// size of a 5K display: the desktop's OpenGL drawing against the drawing on
// the CPU that the native shells have (section 8.5 of
// doc/nexttoonz_phase3_canvas.md). Not a test, and not run by ctest: it
// prints. Build nexttoonz_drag_bench and run it on a machine that does
// nothing else (tools/bench/README.md). MoveBench is the same for a view that
// is panned, zoomed or turned, and for the next frame.
//
// One scene, one row of pointer positions; after each the same frame is drawn
// on both paths, and the parts of it are timed; on the CPU twice, whole and
// only what has changed (ViewerPicture::Kept). OpenGL draws into an
// offscreen buffer and is waited for (glFinish()); what a widget and the
// system's compositor add on top is not here, on either path. Copying the
// CPU's picture to the GPU is timed on its own (Present).

#include "tool_drawing_env.h"

#include "tglcanvasbridge.h"
#include "tools/toolraster.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/levelset.h"
#include "toonz/tcamera.h"
#include "toonz/viewer/toolpainter.h"
#include "toonz/viewer/vieweroverlay.h"
#include "toonz/viewer/viewerpicture.h"
#include "toonz/viewer/viewertiles.h"
#include "tpalette.h"
#include "trop.h"
#include "tsimplecolorstyles.h"
#include "tstroke.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "tvectorrasterizer.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>

using namespace nexttoonz_test;

// present_metal.mm: a copy to a texture of the GPU, in milliseconds; -1
// without Metal
double presentToGpu(const void *pixels, int width, int height, int bytesPerRow);
// and of a rectangle of it, to the same texture every time
double presentPartToGpu(const void *pixels, int width, int height,
                        int bytesPerRow, int x, int y, int w, int h);

namespace {

typedef std::chrono::steady_clock Clock;
double since(Clock::time_point t) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

struct Times {
  std::vector<double> all;
  void add(double ms) { all.push_back(ms); }
  double at(double part) const {
    if (all.empty()) return 0;
    std::vector<double> s = all;
    std::sort(s.begin(), s.end());
    return s[std::min<size_t>(s.size() - 1, size_t(part * s.size()))];
  }
  std::string row() const {
    char t[80];
    std::snprintf(t, sizeof t, "%8.2f %8.2f %8.2f", at(0.5), at(0.95), at(1));
    return t;
  }
};

const TDimension kCamera(1920, 1080);
const double kDpi = 160.0 / 3;  // Stage::inch: a pixel is a unit of the stage

TCanvasAffine canvasAffine(const TAffine &a) {
  return TCanvasAffine(a.a11, a.a12, a.a13, a.a21, a.a22, a.a23);
}

struct Case {
  const char *name;
  TTool::ToolTargetType target;
  bool selection;
  int columns;  // from the top down to: 1 the level drawn on alone, 3 all
  TDimension size;
};

std::ostream &operator<<(std::ostream &out, const Case &c) {
  return out << c.name;
}

TImage::Type imageType(TTool::ToolTargetType target) {
  return target == TTool::VectorImage  ? TImage::VECTOR
         : target == TTool::ToonzImage ? TImage::TOONZ_RASTER
                                       : TImage::RASTER;
}

}  // namespace

class ViewerBench : public ToolDrawing {
public:
  TDimension m_size = TDimension(5120, 2880);
  TOfflineGL *m_gl  = nullptr;
  TRaster32P m_ras;
  bool m_dirtyAll = false;
  TRectD m_dirty;
  ViewerPicture::Kept m_kept;
  int m_row = 0;

  std::map<std::string, Times> m_times;
  std::vector<std::string> m_order;
  void time(const std::string &what, double ms) {
    if (!m_times.count(what)) m_order.push_back(what);
    m_times[what].add(ms);
  }

  // A painted background, a drawing of inks and paints, one of 200 strokes:
  // each a level of the camera's size. The one that is worked on is on top.
  // The drawings are others on each of the \p frames; the background is held.
  void makeScene(TTool::ToolTargetType top, int columns, int frames = 1) {
    m_scene.reset(new ToonzScene());
    m_scene->load(fixturePath("scenes/vector_basic.tnz"));
    TXsheet *xsh = m_scene->getXsheet();
    while (xsh->getColumnCount() > 0) xsh->removeColumn(0);
    m_scene->getCurrentCamera()->setRes(kCamera);
    m_scene->getCurrentCamera()->setSize(
        TDimensionD(kCamera.lx / kDpi, kCamera.ly / kDpi));

    const auto add = [&](int type, const wchar_t *name,
                         const std::vector<TImageP> &drawings) {
      TXshSimpleLevel *sl =
          m_scene->createNewLevel(type, name, kCamera, kDpi)->getSimpleLevel();
      TPalette *palette = sl->getPalette();
      if (palette) {
        palette->setStyle(1, TPixel32(20, 20, 60));
        while (palette->getStyleCount() < 4)
          palette->addStyle(TPixel32(200, 60 * palette->getStyleCount(), 90));
      }
      const int column = xsh->getColumnCount();
      for (int f = 0; f < frames; ++f) {
        const int d = std::min(f + 1, int(drawings.size()));
        if (palette) drawings[d - 1]->setPalette(palette);
        sl->setFrame(TFrameId(d), drawings[d - 1]);
        xsh->setCell(f, column, TXshCell(sl, TFrameId(d)));
      }
    };
    const auto background = [&] {
      TRaster32P ras(kCamera);
      for (int y = 0; y < ras->getLy(); ++y)
        for (int x = 0; x < ras->getLx(); ++x)
          ras->pixels(y)[x] = TPixel32(x * 255 / ras->getLx(), 180,
                                       y * 255 / ras->getLy(), 255);
      TRasterImageP img(new TRasterImage(ras));
      img->setDpi(kDpi, kDpi);
      add(OVL_XSHLEVEL, L"background", {img});
    };
    const auto fullColour = [&] {
      TRaster32P ras(kCamera);
      ras->clear();
      for (int y = 300; y < 780; ++y)  // something to select
        for (int x = 600; x < 1320; ++x)
          if (std::hypot(x - 960, 1.5 * (y - 540)) < 360)
            ras->pixels(y)[x] = TPixel32(90, 40, 160, 255);
      TRasterImageP img(new TRasterImage(ras));
      img->setDpi(kDpi, kDpi);
      add(OVL_XSHLEVEL, L"painting", {img});
    };
    const auto circles = [&](int frame) -> TImageP {
      TRasterCM32P ras(kCamera);
      ras->fill(TPixelCM32(0, 0, 255));
      for (int y = 0; y < ras->getLy(); ++y)
        for (int x = 0; x < ras->getLx(); ++x) {
          const double cx = std::fmod(x + 9.0 * frame, 240.0) - 120,
                       cy = std::fmod(y, 270.0) - 135;
          const double d  = std::hypot(cx, cy) - 90;  // circles, filled
          const int tone =
              std::min(255, std::max(0, int(100 * std::abs(d) - 100)));
          ras->pixels(y)[x] = TPixelCM32(1, d < 0 ? 2 : 0, tone);
        }
      TToonzImageP img(new TToonzImage(ras, ras->getBounds()));
      img->setDpi(kDpi, kDpi);
      return img;
    };
    const auto inksAndPaints = [&] {
      std::vector<TImageP> drawings;
      for (int f = 0; f < frames; ++f) drawings.push_back(circles(f));
      add(TZP_XSHLEVEL, L"inks", drawings);
    };
    const auto lines = [&](int frame) -> TImageP {
      TVectorImageP img(new TVectorImage);
      for (int i = 0; i < 200; ++i) {
        const TPointD at(-850 + 90 * (i % 20), -480 + 100 * (i / 20));
        std::vector<TThickPoint> points;
        for (int k = 0; k < 9; ++k)
          points.push_back(
              TThickPoint(at + 34 * TPointD(std::cos(0.9 * k + i + 0.2 * frame),
                                            std::sin(1.3 * k + i)),
                          1.5 + (k % 3)));
        TStroke *stroke = new TStroke(points);
        stroke->setStyle(1);
        img->addStroke(stroke);
      }
      return img;
    };
    const auto strokes = [&] {
      std::vector<TImageP> drawings;
      for (int f = 0; f < frames; ++f) drawings.push_back(lines(f));
      add(PLI_XSHLEVEL, L"strokes", drawings);
    };

    if (columns > 1) {
      background();
      if (top != TTool::ToonzImage) inksAndPaints();
      if (top != TTool::VectorImage) strokes();
    }
    if (top == TTool::ToonzImage) inksAndPaints();
    if (top == TTool::VectorImage) strokes();
    if (top == TTool::RasterImage) fullColour();
    xsh->updateFrameCount();

    const int current = xsh->getColumnCount() - 1;
    app().scene.setScene(m_scene.get());
    app().xsheet.setXsheet(xsh);
    app().frame.setFrame(0);
    app().column.setColumnIndex(current);
    app().object.setObjectId(TStageObjectId::ColumnId(current));
    app().level.setLevel(xsh->getCell(0, current).m_level.getPointer());
    TTool::setApplication(&app());
  }

  ImagePainter::VisualSettings visualSettings() const {
    ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
    vs.m_forSceneIcon               = false;
    return vs;
  }
  void visit(Stage::RasterPainter &painter) {
    Stage::visit(painter, m_scene.get(), m_scene->getXsheet(), m_row);
  }
  TRectD camera() const { return m_scene->getCurrentCamera()->getStageRect(); }

  // The parts of SceneViewer::paintGL() that are always there. \p clip: only
  // these pixels, as after GLInvalidateRect(). \p parts: wait for each part.
  void drawGl(const TRect &clip, bool parts, const std::string &name) {
    const TRect all(0, 0, m_size.lx - 1, m_size.ly - 1);
    m_gl->makeCurrent();
    glFinish();
    glViewport(0, 0, m_size.lx, m_size.ly);
    const auto start = Clock::now();
    auto last        = start;
    const auto part  = [&](const char *what) {
      if (!parts) return;
      glFinish();
      time(name + ": " + what, since(last));
      last = Clock::now();
    };
    if (clip != all) {
      glEnable(GL_SCISSOR_TEST);
      glScissor(clip.x0, clip.y0, clip.getLx(), clip.getLy());
    }
    glPushMatrix();
    glLoadIdentity();
    glTranslated(0.5 * m_size.lx, 0.5 * m_size.ly, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.5, 0.5, 0.5, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    {
      TLegacyGlCanvas frame;
      drawUnder(frame.canvas());
    }
    part("background, table");
    {
      Stage::RasterPainter painter(m_size, viewer().view, clip,
                                   visualSettings(), true);
      visit(painter);
      painter.flushRasterImages();
    }
    part("scene");
    {
      TLegacyGlCanvas frame;
      drawOver(frame.canvas());
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    {
      TGlToolPainter gl(2);
      paint(gl.painter());
    }
    part("camera box, tool");
    if (!parts) {
      glFinish();
      time(name, since(start));
    }
    glPopMatrix();
    glDisable(GL_SCISSOR_TEST);
    EXPECT_EQ(glGetError(), GLenum(GL_NO_ERROR));
  }

  void drawUnder(TCanvas &canvas) {
    canvas.save();
    canvas.concat(canvasAffine(viewer().view));
    ViewerOverlay::drawTable(canvas, TPixel32(153, 166, 179),
                             TPixel32(128, 128, 128));
    ViewerOverlay::drawColorCard(canvas, camera(), TPixel32(255, 255, 255));
    canvas.restore();
  }
  void drawOver(TCanvas &canvas) {
    canvas.save();
    canvas.concat(canvasAffine(viewer().view));
    ViewerOverlay::drawCameraBox(canvas, camera(), canvas.pixelSize(),
                                 ViewerOverlay::CameraLine::Dashed);
    canvas.restore();
  }

  // The same frame as ViewerPicture::draw() makes it, and the tool.
  void drawCanvas(const std::string &name) {
    const auto onCanvas = [&](const std::function<void(TCanvas &)> &draw) {
      ASSERT_TRUE(TVectorRasterizer::drawOnCanvas(m_ras, [&](TCanvas &canvas) {
        canvas.concat(
            TCanvasAffine::translation(0.5 * m_size.lx, 0.5 * m_size.ly));
        draw(canvas);
      }));
    };
    const auto start = Clock::now();
    auto last        = start;
    const auto part  = [&](const char *what) {
      time(name + ": " + what, since(last));
      last = Clock::now();
    };
    m_ras->fill(TPixel32(128, 128, 128));
    part("background");
    onCanvas([&](TCanvas &canvas) { drawUnder(canvas); });
    part("table, colour card");
    double inside = 0;
    ToonzScene::drawFrame(m_ras, viewer().view, visualSettings(), false,
                          [&](Stage::RasterPainter &painter) {
                            const auto t = Clock::now();
                            visit(painter);
                            painter.flushRasterImages();
                            inside = since(t);
                          });
    time(name + ": scene, its columns", inside);
    time(name + ": scene, its own layer (clear, blend)", since(last) - inside);
    last = Clock::now();
    onCanvas([&](TCanvas &canvas) { drawOver(canvas); });
    part("camera box");
    onCanvas([&](TCanvas &canvas) {
      TToolPainter::View view;
      view.devPixRatio = 2;
      TToolPainter painter(canvas, view);
      paint(painter);
    });
    part("tool");
    time(name, since(start));
  }

  // The same picture, drawing only what has changed: ViewerPicture::Kept.
  void drawKept(const std::string &name, bool measured) {
    ViewerPicture::Options options;
    options.view      = viewer().view;
    options.colorCard = true;
    options.meshes    = false;
    ViewerPicture::Changes changes;
    TXsheet *xsh = m_scene->getXsheet();
    changes.image =
        xsh->getCell(0, xsh->getColumnCount() - 1).getImage(false).getPointer();
    if (!m_dirtyAll) changes.where = m_dirty;
    double tool      = 0;
    const auto start = Clock::now();
    ASSERT_TRUE(m_kept.draw(m_size, m_scene.get(), 0, options, changes,
                            [&](TCanvas &canvas) {
                              const auto t = Clock::now();
                              TToolPainter::View view;
                              view.devPixRatio = 2;
                              {
                                TToolPainter painter(canvas, view);
                                paint(painter);
                              }
                              tool = since(t);
                            }));
    const double ms = since(start);
    const TRect r   = m_kept.changed();
    const double copy =
        r.isEmpty()
            ? 0
            : presentPartToGpu(m_kept.picture()->getRawData(), m_size.lx,
                               m_size.ly, m_size.lx * int(sizeof(TPixel32)),
                               r.x0, r.y0, r.getLx(), r.getLy());
    if (!measured) return;
    time(name + ": all but the tool", ms - tool);
    time(name + ": tool", tool);
    time(name + ": copied to the GPU", copy);
    time(name, ms + copy);
    time(name + ": % of the view",
         100.0 * r.getLx() * r.getLy() / m_size.lx / m_size.ly);
  }

  // The view or the frame is another, and nothing says what of the scene is.
  // Then the same once more: with nothing to draw, it is the time that
  // looking for what has changed takes.
  void drawMoved(const std::string &name) {
    ViewerPicture::Options options;
    options.view      = viewer().view;
    options.colorCard = true;
    options.meshes    = false;
    auto start        = Clock::now();
    ASSERT_TRUE(m_kept.draw(m_size, m_scene.get(), m_row, options));
    const double ms = since(start);
    const TRect r   = m_kept.changed();
    const double copy =
        r.isEmpty()
            ? 0
            : presentPartToGpu(m_kept.picture()->getRawData(), m_size.lx,
                               m_size.ly, m_size.lx * int(sizeof(TPixel32)),
                               r.x0, r.y0, r.getLx(), r.getLy());
    start = Clock::now();
    ASSERT_TRUE(m_kept.draw(m_size, m_scene.get(), m_row, options));
    time(name + ": comparing alone", since(start));
    time(name + ": drawn", ms);
    time(name + ": copied to the GPU", copy);
    time(name, ms + copy);
  }

  // It is the picture that drawing everything gives.
  void checkKept(bool tool = true) {
    ViewerPicture::Options options;
    options.view      = viewer().view;
    options.colorCard = true;
    options.meshes    = false;
    TRaster32P whole(m_size);
    ASSERT_TRUE(ViewerPicture::draw(whole, m_scene.get(), m_row, options));
    if (tool)
      TVectorRasterizer::drawOnCanvas(whole, [&](TCanvas &canvas) {
        canvas.concat(
            TCanvasAffine::translation(0.5 * m_size.lx, 0.5 * m_size.ly));
        TToolPainter::View view;
        view.devPixRatio = 2;
        TToolPainter painter(canvas, view);
        paint(painter);
      });
    for (int y = 0; y < m_size.ly; ++y)
      ASSERT_EQ(std::memcmp(whole->pixels(y), m_kept.picture()->pixels(y),
                            m_size.lx * sizeof(TPixel32)),
                0)
          << "row " << y;
  }

  void save(const TRaster32P &ras, const std::string &name) {
    if (!qEnvironmentVariableIsSet("NEXTTOONZ_TOOL_PICTURES")) return;
    QImage image(ras->getLx(), ras->getLy(), QImage::Format_RGB32);
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x) {
        const TPixel32 p = ras->pixels(y)[x];
        image.setPixel(x, ras->getLy() - 1 - y, qRgb(p.r, p.g, p.b));
      }
    image.save(qEnvironmentVariable("NEXTTOONZ_TOOL_PICTURES") + "/" +
               QString::fromStdString(name) + ".png");
  }

  void savePictures(const std::string &name) {
    save(m_ras, name + "_canvas");
    m_gl->makeCurrent();
    save(m_gl->getRaster(), name + "_gl");
  }

  // What the first of these draws has to load is not counted.
  void forgetTimes() {
    m_times.clear();
    m_order.clear();
  }

  // The camera is 85 % of the view's height or width.
  double fittingZoom() const {
    return 0.85 * std::min(double(m_size.lx) / kCamera.lx,
                           double(m_size.ly) / kCamera.ly);
  }
  void setView(const TAffine &view) {
    viewer().view        = view;
    viewer().pixelSize   = 1 / std::sqrt(view.det());
    viewer().devPixRatio = 2;
  }

  // The scene again, with one column at a time.
  void eachColumn() {
    TXsheet *xsh    = m_scene->getXsheet();
    const int n     = xsh->getColumnCount();
    const auto show = [&](int column) {
      for (int i = 0; i < n; ++i)
        xsh->getColumn(i)->setCamstandVisible(column == n || i == column);
    };
    for (int column = 0; n > 1 && column < n; ++column) {
      show(column);
      const std::string name =
          ::to_string(xsh->getCell(0, column).m_level->getName());
      for (int i = 0; i < 20; ++i) {
        m_gl->makeCurrent();
        glFinish();
        auto t = Clock::now();
        {
          Stage::RasterPainter painter(m_size, viewer().view, TRect(m_size),
                                       visualSettings(), true);
          visit(painter);
          painter.flushRasterImages();
        }
        glFinish();
        time("only the column \"" + name + "\": OpenGL", since(t));
        double inside = 0;
        ToonzScene::drawFrame(m_ras, viewer().view, visualSettings(), false,
                              [&](Stage::RasterPainter &painter) {
                                const auto start = Clock::now();
                                visit(painter);
                                painter.flushRasterImages();
                                inside = since(start);
                              });
        time("only the column \"" + name + "\": CPU", inside);
      }
    }
    show(n);
  }

  // An event, and the frame that it asks for.
  void step(const std::function<void()> &event, bool measured) {
    m_dirtyAll   = false;
    m_dirty      = TRectD();
    const auto t = Clock::now();
    event();
    const double ms = since(t);
    const TRect all(0, 0, m_size.lx - 1, m_size.ly - 1);
    TRect clip = all;
    if (!m_dirtyAll && !m_dirty.isEmpty())  // SceneViewer::getActualClipRect()
      clip = convert(viewer().view * m_dirty.enlarge(3)) +
             TPoint(m_size.lx / 2, m_size.ly / 2);
    clip *= all;
    drawKept("canvas on the CPU, only what changed", measured);
    if (!measured) {
      drawGl(all, false, "warm");
      forgetTimes();
      return;
    }
    time("event: the tool", ms);
    time("asked to redraw, % of the view",
         100.0 * clip.getLx() * clip.getLy() / all.getLx() / all.getLy());
    drawGl(clip, false, "OpenGL, what was asked for");
    drawGl(all, false, "OpenGL, the whole view");
    drawGl(all, true, "OpenGL, the whole view");
    drawCanvas("canvas on the CPU, the whole view");
  }

  void report(const std::string &title) {
    std::printf("\n%s\n%-58s %8s %8s %8s\n", title.c_str(), "", "median", "95%",
                "longest");
    for (const std::string &what : m_order)
      std::printf("%-58s %s\n", what.c_str(), m_times[what].row().c_str());
  }
};

class DragBench : public ViewerBench,
                  public ::testing::WithParamInterface<Case> {};

TEST_P(DragBench, Frames) {
  const Case &c = GetParam();
  m_size        = c.size;
  makeScene(c.target, c.columns);
  const char *toolName = c.selection ? T_Selection : T_Brush;
  use(toolName, c.target);
  if (HasFatalFailure()) return;
  app().tool.onImageChanged(imageType(c.target));
  setView(TScale(fittingZoom()));
  viewer().invalidated = [this](const TRectD &rect) {
    if (rect.isEmpty()) m_dirtyAll = true;
    m_dirty = m_dirty.isEmpty() ? rect : m_dirty + rect;
  };
  // the pixels a tool puts into a drawing: the core's own, as a native shell
  TToolRaster::install(nullptr);

  std::unique_ptr<TOfflineGL> gl(new TOfflineGL(m_size));
  m_gl  = gl.get();
  m_ras = TRaster32P(m_size);

  const int count = 120;
  const auto path = [&](int i) {
    const double t = 2 * M_PI * i / count;
    return TPointD(700 * std::sin(t), 380 * std::sin(2 * t));
  };
  if (c.selection) {
    set("Type:", L"Rectangular");
    move(TPointD(-600, -330));
    down(TPointD(-600, -330));
    drag(TPointD(0, 0));
    drag(TPointD(600, 330));
    up(TPointD(600, 330));
    // strokes are taken hold of at one of them, pictures anywhere
    TPointD hold(3, 2);
    TXsheet *xsh  = m_scene->getXsheet();
    const int top = xsh->getColumnCount() - 1;
    if (const TVectorImageP vi = xsh->getCell(0, top).getImage(false)) {
      const TThickPoint p =
          vi->getStroke(vi->getStrokeCount() / 2 + 9)->getPoint(0.5);
      hold = TPointD(p.x, p.y);
    }
    move(hold);
    step([&] { down(hold); }, false);
    for (int i = 1; i <= count; ++i) {
      step([&] { drag(hold + 0.4 * path(i)); }, true);
      if (i == count / 8) savePictures(c.name);
    }
    checkKept();
    up(hold + 0.4 * path(count));
  } else {
    move(path(0));
    step([&] { down(path(0)); }, false);
    for (int i = 1; i <= count; ++i) step([&] { drag(path(i)); }, true);
    savePictures(c.name);
    checkKept();
    up(path(count));
  }

  eachColumn();
  for (int i = 0; i < 20; ++i)
    time("canvas on the CPU: copied to the GPU",
         presentToGpu(m_ras->getRawData(), m_size.lx, m_size.ly,
                      m_ras->getWrap() * int(sizeof(TPixel32))));
  report(std::string(c.name) + ", " + std::to_string(m_size.lx) + " x " +
         std::to_string(m_size.ly) + ", " +
         std::to_string(m_scene->getXsheet()->getColumnCount()) + " columns, " +
         std::to_string(count) + " events (ms)");
  viewer().invalidated = nullptr;
  m_tool->onDeactivate();
}

// The view moves, or the frame is another
struct Move {
  const char *name;
  enum What { Pan, Zoom, Turn, Frame } what;
  double closer;  // than the zoom at which the whole camera is seen
  TDimension size;
};

std::ostream &operator<<(std::ostream &out, const Move &m) {
  return out << m.name;
}

class MoveBench : public ViewerBench,
                  public ::testing::WithParamInterface<Move> {};

TEST_P(MoveBench, Frames) {
  const Move &m    = GetParam();
  m_size           = m.size;
  const int frames = m.what == Move::Frame ? 8 : 1;
  makeScene(TTool::VectorImage, 3, frames);
  use(T_Hand, TTool::VectorImage);
  if (HasFatalFailure()) return;
  std::unique_ptr<TOfflineGL> gl(new TOfflineGL(m_size));
  m_gl  = gl.get();
  m_ras = TRaster32P(m_size);

  // as from a trackpad: whole pixels of the display, a few percent, a degree
  const double zoom = m.closer * fittingZoom();
  const auto place  = [&](int i) {
    const double t = 2 * M_PI * i / 60;
    TAffine view   = TTranslation(0.5, 0.25) * TScale(zoom);
    if (m.what == Move::Pan)
      view = TTranslation(tround(0.08 * m_size.lx * std::sin(t)),
                          tround(0.08 * m_size.ly * std::sin(2 * t))) *
             view;
    if (m.what == Move::Zoom) view = TScale(1 + 0.4 * std::sin(t)) * view;
    if (m.what == Move::Turn) view = TRotation(20 * std::sin(t)) * view;
    if (m.what == Move::Frame) m_row = i % frames;
    setView(view);
  };
  place(0);
  drawMoved("warm");
  const TRect all(m_size);
  drawGl(all, false, "warm");
  forgetTimes();
  for (int i = 1; i <= 60; ++i) {
    place(i);
    drawMoved("canvas on the CPU, kept");
    drawGl(all, false, "OpenGL, the whole view");
    if (i % 5 == 0) {
      const auto start = Clock::now();
      ViewerPicture::Options options;
      options.view      = viewer().view;
      options.colorCard = true;
      options.meshes    = false;
      ASSERT_TRUE(ViewerPicture::draw(m_ras, m_scene.get(), m_row, options));
      time("canvas on the CPU, the whole view", since(start));
      checkKept(false);
      if (HasFatalFailure()) return;
    }
  }
  savePictures(m.name);
  report(std::string(m.name) + ", " + std::to_string(m_size.lx) + " x " +
         std::to_string(m_size.ly) + ", 60 steps (ms)");
}

//-----------------------------------------------------------------------------
// The picture in tiles (ViewerPicture::Tiles): what is left to the thread
// that calls, and how long until all of it is there

class TileBench : public MoveBench {
public:
  // The graphics card's side is timed in the program itself (native.py)
  class Store final : public ViewerPicture::TileStore {
  public:
    std::atomic<int> made{0};
    void make(int, const TRaster32P &) override { ++made; }
    void change(int, const TRect &, const TRaster32P &) override {}
    void drop(int) override {}
  } m_store;
  ViewerPicture::Tiles m_tiles{m_store, nullptr};
  ViewerPicture::Options m_options;

  void step(const std::string &what, ViewerPicture::Tiles::What kind,
            bool andAround                        = false,
            const ViewerPicture::Changes &changes = ViewerPicture::Changes()) {
    const int made   = m_store.made;
    const auto start = Clock::now();
    ASSERT_TRUE(
        m_tiles.draw(m_size, m_scene.get(), m_row, m_options, kind, changes));
    time(what + ", the calling thread", since(start));
    m_tiles.finish();
    if (m_store.made != made)
      time(what + ", until all in view is there", since(start));
    if (andAround) m_tiles.finish(true);
  }
};

class TileDragBench : public TileBench {};

// A large selection is dragged, with \p closer copies of the columns below
TEST_P(TileDragBench, Frames) {
  const Move &m                      = GetParam();
  m_size                             = m.size;
  const TTool::ToolTargetType target = m.what == Move::Pan ? TTool::VectorImage
                                       : m.what == Move::Zoom
                                           ? TTool::ToonzImage
                                           : TTool::RasterImage;
  makeScene(target, 3);
  TXsheet *xsh  = m_scene->getXsheet();
  const int own = xsh->getColumnCount() - 1;
  // (what is worked on is to stay the last)
  for (int k = 1; k < int(m.closer); ++k)
    for (int c = 0; c < own; ++c) {
      xsh->insertColumn(own);
      xsh->setCell(0, own, xsh->getCell(0, c));
      xsh->getStageObject(TStageObjectId::ColumnId(own))
          ->setOffset(TPointD(0.1 * k, 0.07 * k));
    }
  const int top = xsh->getColumnCount() - 1;
  app().column.setColumnIndex(top);
  app().object.setObjectId(TStageObjectId::ColumnId(top));
  use(T_Selection, target);
  if (HasFatalFailure()) return;
  app().tool.onImageChanged(imageType(target));
  setView(TScale(fittingZoom()));
  viewer().invalidated = [this](const TRectD &rect) {
    if (rect.isEmpty()) m_dirtyAll = true;
    m_dirty = m_dirty.isEmpty() ? rect : m_dirty + rect;
  };
  TToolRaster::install(nullptr);
  m_options.view      = viewer().view;
  m_options.colorCard = true;
  m_options.column    = top;

  const auto show = [&] {
    ViewerPicture::Changes changes;
    const TImageP image = m_tool->getImage(false);
    changes.image       = image.getPointer();
    // (as ShellViewport says it: anywhere in the drawing, if not where)
    if (!m_dirtyAll) changes.where = m_dirty.enlarge(3);
    m_dirtyAll = false;
    m_dirty    = TRectD();
    step("a step", ViewerPicture::Tiles::Some, false, changes);
  };
  ASSERT_TRUE(m_tiles.draw(m_size, m_scene.get(), 0, m_options,
                           ViewerPicture::Tiles::All));
  m_tiles.finish(true);
  set("Type:", L"Rectangular");
  move(TPointD(-600, -330));
  down(TPointD(-600, -330));
  drag(TPointD(0, 0));
  drag(TPointD(600, 330));
  up(TPointD(600, 330));
  TPointD hold(3, 2);
  if (const TVectorImageP vi = xsh->getCell(0, top).getImage(false)) {
    const TThickPoint p =
        vi->getStroke(vi->getStrokeCount() / 2 + 9)->getPoint(0.5);
    hold = TPointD(p.x, p.y);
  }
  move(hold);
  down(hold);
  std::size_t most = 0;
  for (int i = 1; i <= 120; ++i) {
    const double t   = 2 * M_PI * i / 120;
    const auto start = Clock::now();
    drag(hold + TPointD(280 * std::sin(t), 150 * std::sin(2 * t)));
    time("event: the tool", since(start));
    show();
    if (HasFatalFailure()) return;
    most = std::max(most, m_tiles.copyBytes());
    if (i == 3) forgetTimes();
  }
  up(hold);
  report(std::string(m.name) + ", " + std::to_string(top + 1) + " columns, " +
         std::to_string(most >> 20) + " MB of copies (ms)");
  viewer().invalidated = nullptr;
  m_tool->onDeactivate();
}

class TileColourBench : public TileBench {};

// The colour of a style is dragged to and fro. Pan: of lines, Turn: of ten
// times as many, Zoom: of Toonz raster; closer: the column is the uppermost
// (1), or there are so many less one above it.
TEST_P(TileColourBench, Frames) {
  const Move &m = GetParam();
  m_size        = m.size;
  makeScene(m.what == Move::Zoom ? TTool::ToonzImage : TTool::VectorImage, 3);
  TXsheet *xsh        = m_scene->getXsheet();
  const int of        = xsh->getColumnCount() - 1;
  const TImageP image = xsh->getCell(0, of).getImage(true);
  if (m.what == Move::Turn) {
    const TVectorImageP vi = image;
    const int n            = vi->getStrokeCount();
    for (int k = 1; k < 10; ++k)
      for (int i = 0; i < n; ++i) {
        TStroke *stroke = new TStroke(*vi->getStroke(i));
        stroke->transform(TTranslation(9 * k, 5 * k), false);
        vi->addStroke(stroke);
      }
  }
  for (int k = 1; k < int(m.closer); ++k) {
    const int column = xsh->getColumnCount();
    xsh->insertColumn(column);
    xsh->setCell(0, column, xsh->getCell(0, 1));  // (of another palette)
    xsh->getStageObject(TStageObjectId::ColumnId(column))
        ->setOffset(TPointD(0.1 * k, 0.07 * k));
  }
  TPalette *palette = image->getPalette();
  ASSERT_TRUE(palette);
  m_options.view      = TTranslation(0.5, 0.25) * TScale(fittingZoom());
  m_options.colorCard = true;
  ASSERT_TRUE(m_tiles.draw(m_size, m_scene.get(), 0, m_options,
                           ViewerPicture::Tiles::All));
  m_tiles.finish(true);
  std::size_t most = 0;
  for (int i = 1; i <= 60; ++i) {
    TColorStyle *style = palette->getStyle(1)->clone();
    style->setMainColor(TPixel32(4 * i, 255 - 4 * i, 90));
    palette->setStyle(1, style);
    const int made = m_store.made;
    ViewerPicture::Changes changes;
    changes.palette = palette;
    step("a colour", ViewerPicture::Tiles::Some, false, changes);
    if (HasFatalFailure()) return;
    ASSERT_NE(m_store.made, made);
    most = std::max(most, m_tiles.copyBytes());
    if (i == 3) forgetTimes();
  }
  report(std::string(m.name) + ", " + std::to_string(xsh->getColumnCount()) +
         " columns, " + std::to_string(most >> 20) + " MB of copies (ms)");
}

class TileSceneColourBench : public TileBench {};

// The same in every scene of the reference project: of all the colours of its
// first frame the one that takes the longest
TEST_P(TileSceneColourBench, Frames) {
  m_size = GetParam().size;
  for (const TFilePath &path :
       TSystem::readDirectory(TFilePath(fixturePath("scenes")))) {
    if (path.getType() != "tnz") continue;
    m_scene.reset(new ToonzScene());
    m_scene->load(path);
    m_options.view   = ViewerPicture::fitCamera(m_scene.get(), 0, m_size, 0.95);
    m_options.camera = m_options.table = m_options.colorCard = true;
    ASSERT_TRUE(m_tiles.draw(m_size, m_scene.get(), 0, m_options,
                             ViewerPicture::Tiles::All));
    m_tiles.finish(true);
    // how long until it is there; 0: nothing of the picture has it
    const auto change = [&](TPalette *palette, int s, int i) {
      TColorStyle *style = palette->getStyle(s)->clone();
      style->setMainColor(TPixel32(4 * i, 255 - 4 * i, 90));
      palette->setStyle(s, style);
      ViewerPicture::Changes changes;
      changes.palette  = palette;
      const int made   = m_store.made;
      const auto start = Clock::now();
      step("a colour", ViewerPicture::Tiles::Some, false, changes);
      return m_store.made == made ? 0. : since(start);
    };
    std::set<TPalette *> palettes;
    TLevelSet *levels = m_scene->getLevelSet();
    for (int i = 0; i < levels->getLevelCount(); ++i)
      if (TXshSimpleLevel *sl = levels->getLevel(i)->getSimpleLevel())
        if (sl->getPalette()) palettes.insert(sl->getPalette());
    double longest = 0;
    std::pair<TPalette *, int> of;
    for (TPalette *palette : palettes)
      for (int s = 1; s < palette->getStyleCount(); ++s) {
        const double t = std::max(change(palette, s, 1), change(palette, s, 2));
        if (t > longest) longest = t, of = {palette, s};
      }
    if (HasFatalFailure()) return;
    forgetTimes();
    if (longest > 0) {
      for (int i = 3; i < 33; ++i) change(of.first, of.second, i);
      // and all is looked at, as when it is over
      for (int i = 0; i < 5; ++i)
        step("when it is over", ViewerPicture::Tiles::All);
      report(path.getName() + ", style " + std::to_string(of.second) + " (ms)");
    }
    m_tiles.clear();
  }
}

TEST_P(TileBench, Tiles) {
  const Move &m = GetParam();
  m_size        = m.size;
  if (m.what == Move::Pan || m.what == Move::Turn) {
    makeScene(TTool::VectorImage, 3);
    if (m.what == Move::Turn) {  // made to be heavy: 2000 strokes
      const TVectorImageP vi =
          m_scene->getXsheet()->getCell(0, 2).getImage(true);
      const int n = vi->getStrokeCount();
      for (int k = 1; k < 10; ++k)
        for (int i = 0; i < n; ++i) {
          TStroke *stroke = new TStroke(*vi->getStroke(i));
          stroke->transform(TTranslation(9 * k, 5 * k), false);
          vi->addStroke(stroke);
        }
    }
    m_options.colorCard = true;
    const TAffine view  = TTranslation(0.5, 0.25) * TScale(fittingZoom());
    for (int i = 0; i < 12; ++i) {
      // another scale each time: nothing is there
      m_options.view = TScale(1 + 0.001 * i) * view;
      if (i == 1) forgetTimes();
      step("another scale", ViewerPicture::Tiles::View, true);
    }
    m_options.view = TTranslation(3, 2) * m_options.view;
    step("(to its place)", ViewerPicture::Tiles::View, true);
    for (int i = 0; i < 64; ++i) {
      m_options.view = TTranslation(40, 0) * m_options.view;
      step("a pan by 40 pixels", ViewerPicture::Tiles::View, i % 4 == 3);
    }
    for (int i = 0; i < 12; ++i) step("nothing new", ViewerPicture::Tiles::All);
    report(std::string(m.name) + " (ms)");
    return;
  }
  // Every scene of the reference project, a few of its frames
  for (const TFilePath &path :
       TSystem::readDirectory(TFilePath(fixturePath("scenes")))) {
    if (path.getType() != "tnz") continue;
    m_scene.reset(new ToonzScene());
    m_scene->load(path);
    m_row            = 0;
    m_options.view   = ViewerPicture::fitCamera(m_scene.get(), 0, m_size, 0.95);
    m_options.camera = m_options.table = m_options.colorCard = true;
    const int frames = std::max(1, m_scene->getFrameCount());
    forgetTimes();
    for (int i = 0; i <= 12; ++i) {
      m_row = i % frames;
      step("a frame", ViewerPicture::Tiles::All, true);
      const auto start = Clock::now();
      m_tiles.doIdleWork();
      time("the overview, the calling thread", since(start));
      m_tiles.doIdleWork(true);
      time("the overview, until it is there", since(start));
      if (i == 0) forgetTimes();
      // (the next time all of it, at the same scale: as when a frame is seen
      // for the first time)
      m_options.view = TTranslation(i % 2 ? 0.5 : -0.5, 0) * m_options.view;
    }
    report(path.getName() + ", " + std::to_string(frames) + " frames (ms)");
    m_tiles.clear();
  }
}

namespace {
const TDimension k5K(5120, 2880), kHalf(2560, 1440), kIpad(2360, 1640);
const TTool::ToolTargetType V = TTool::VectorImage, T = TTool::ToonzImage,
                            R = TTool::RasterImage;
}  // namespace

INSTANTIATE_TEST_SUITE_P(
    , DragBench,
    ::testing::Values(Case{"brush_vector_5k", V, false, 3, k5K},
                      Case{"brush_toonz_5k", T, false, 3, k5K},
                      Case{"brush_full_colour_5k", R, false, 3, k5K},
                      Case{"selection_vector_5k", V, true, 3, k5K},
                      Case{"selection_toonz_5k", T, true, 3, k5K},
                      Case{"selection_full_colour_5k", R, true, 3, k5K},
                      Case{"brush_vector_alone_5k", V, false, 1, k5K},
                      Case{"brush_toonz_alone_5k", T, false, 1, k5K},
                      Case{"brush_vector_half", V, false, 3, kHalf},
                      Case{"brush_toonz_half", T, false, 3, kHalf}),
    [](const ::testing::TestParamInfo<Case> &info) {
      return std::string(info.param.name);
    });

INSTANTIATE_TEST_SUITE_P(
    , TileBench,
    ::testing::Values(Move{"tiles_5k", Move::Pan, 1, k5K},
                      Move{"tiles_heavy_5k", Move::Turn, 1, k5K},
                      Move{"tiles_scenes_5k", Move::Frame, 1, k5K},
                      Move{"tiles_ipad", Move::Pan, 1, kIpad}),
    [](const ::testing::TestParamInfo<Move> &info) {
      return std::string(info.param.name);
    });

INSTANTIATE_TEST_SUITE_P(
    , TileDragBench,
    ::testing::Values(Move{"tiles_selection_vector_5k", Move::Pan, 1, k5K},
                      Move{"tiles_selection_toonz_5k", Move::Zoom, 1, k5K},
                      Move{"tiles_selection_colour_5k", Move::Turn, 1, k5K},
                      Move{"tiles_selection_vector_many_5k", Move::Pan, 4, k5K},
                      Move{"tiles_selection_toonz_many_5k", Move::Zoom, 4, k5K},
                      Move{"tiles_selection_colour_many_5k", Move::Turn, 4,
                           k5K}),
    [](const ::testing::TestParamInfo<Move> &info) {
      return std::string(info.param.name);
    });

INSTANTIATE_TEST_SUITE_P(
    , TileColourBench,
    ::testing::Values(Move{"tiles_colour_vector_5k", Move::Pan, 1, k5K},
                      Move{"tiles_colour_heavy_5k", Move::Turn, 1, k5K},
                      Move{"tiles_colour_toonz_5k", Move::Zoom, 1, k5K},
                      Move{"tiles_colour_vector_below_5k", Move::Pan, 10, k5K},
                      Move{"tiles_colour_toonz_below_5k", Move::Zoom, 10, k5K}),
    [](const ::testing::TestParamInfo<Move> &info) {
      return std::string(info.param.name);
    });

INSTANTIATE_TEST_SUITE_P(, TileSceneColourBench,
                         ::testing::Values(Move{"tiles_colour_scenes_5k",
                                                Move::Pan, 1, k5K}),
                         [](const ::testing::TestParamInfo<Move> &info) {
                           return std::string(info.param.name);
                         });

INSTANTIATE_TEST_SUITE_P(
    , MoveBench,
    ::testing::Values(Move{"pan_5k", Move::Pan, 1, k5K},
                      Move{"pan_close_5k", Move::Pan, 3, k5K},
                      Move{"zoom_5k", Move::Zoom, 1, k5K},
                      Move{"turn_5k", Move::Turn, 1, k5K},
                      Move{"frame_5k", Move::Frame, 1, k5K},
                      Move{"pan_half", Move::Pan, 1, kHalf},
                      Move{"pan_close_half", Move::Pan, 3, kHalf},
                      Move{"zoom_half", Move::Zoom, 1, kHalf},
                      Move{"turn_half", Move::Turn, 1, kHalf},
                      Move{"frame_half", Move::Frame, 1, kHalf},
                      Move{"pan_ipad", Move::Pan, 1, kIpad},
                      Move{"pan_close_ipad", Move::Pan, 3, kIpad},
                      Move{"zoom_ipad", Move::Zoom, 1, kIpad},
                      Move{"turn_ipad", Move::Turn, 1, kIpad},
                      Move{"frame_ipad", Move::Frame, 1, kIpad}),
    [](const ::testing::TestParamInfo<Move> &info) {
      return std::string(info.param.name);
    });
