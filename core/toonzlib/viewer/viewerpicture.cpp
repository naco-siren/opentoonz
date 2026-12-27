#include "toonz/viewer/viewerpicture.h"

#include "toonz/onionskinmask.h"
#include "toonz/sceneproperties.h"
#include "toonz/stage.h"
#include "toonz/stageplayer.h"
#include "toonz/stagevisitor.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/stageparts.h"
#include "toonz/withoutopengl.h"
#include "tcanvasutil.h"
#include "tparallel.h"
#include "trop.h"
#include "tvectorrasterizer.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace {

// Where the current camera is, as the viewer places its box.
TAffine cameraPlacement(TXsheet *xsh, int row) {
  TStageObject *camera =
      xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
  return camera->getPlacement(row) * TScale((1000 + camera->getZ(row)) / 1000);
}

// How the scene is drawn in a viewer: as in a frame of the camera stand, and
// with the Plastic deformations, which icons leave out.
ImagePainter::VisualSettings visualSettings(
    const ViewerPicture::Options &options) {
  ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
  vs.m_forSceneIcon               = false;
  vs.m_plasticVisualSettings.m_drawMeshesWireframe = options.meshes;
  return vs;
}

// What is drawn around the scene: below it and above it.
class Surroundings {
  ToonzScene *m_scene;
  const ViewerPicture::Options &m_options;
  // to the raster's pixels, from its bottom left corner
  TAffine m_cameraAff, m_tableAff;
  TRectD m_camera;
  TStageObject *m_cameraObject;
  bool m_isTableVisible;

  // What is given in the camera's or the table's coordinates.
  template <class Paint>
  static void in(TCanvas &canvas, const TAffine &aff, Paint paint) {
    canvas.save();
    canvas.concat(toCanvas(aff));
    paint();
    canvas.restore();
  }

public:
  Surroundings(const TDimension &size, ToonzScene *scene, int row,
               const ViewerPicture::Options &options)
      : m_scene(scene), m_options(options) {
    TXsheet *xsh = scene->getXsheet();
    const TAffine view =
        TTranslation(0.5 * size.lx, 0.5 * size.ly) * options.view;
    m_cameraAff = view * cameraPlacement(xsh, row);
    m_camera    = scene->getCurrentCamera()->getStageRect();

    TStageObject *table = xsh->getStageObject(TStageObjectId::TableId);
    m_tableAff          = view * table->getPlacement(row);
    m_cameraObject =
        xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
    TAffine unused;
    m_isTableVisible = TStageObject::perspective(
        unused, m_cameraObject->getPlacement(row), m_cameraObject->getZ(row),
        table->getPlacement(row), table->getZ(row), 0);
  }

  void drawUnder(TCanvas &canvas) const {
    if (m_options.table && m_isTableVisible)
      in(canvas, m_tableAff, [&] {
        ViewerOverlay::drawTable(canvas, m_options.tableColor,
                                 m_options.background);
      });
    if (m_options.colorCard)
      in(canvas, m_cameraAff, [&] {
        TPixel32 color = m_scene->getProperties()->getBgColor();
        color.m        = 255;
        ViewerOverlay::drawColorCard(canvas, m_camera, color);
      });
  }

  void drawOver(TCanvas &canvas) const {
    if (m_options.fieldGuide)
      in(canvas, m_tableAff, [&] {
        const TSceneProperties *properties = m_scene->getProperties();
        ViewerOverlay::drawFieldGuide(canvas, properties->getFieldGuideSize(),
                                      properties->getFieldGuideAspectRatio(),
                                      m_options.text);
      });
    in(canvas, m_cameraAff, [&] {
      if (m_options.camera) {
        const auto line = ViewerOverlay::CameraLine::Dashed;
        ViewerOverlay::drawCameraBox(canvas, m_camera, canvas.pixelSize(),
                                     line);
        ViewerOverlay::drawCameraName(
            canvas, m_camera, m_cameraObject->getName(), line, m_options.text);
      }
      if (m_options.safeAreas)
        ViewerOverlay::drawSafeAreas(canvas, m_camera, m_options.safeAreaList);
    });
  }
};

// The depth of the farthest layer of a frame.
class Depth final : public Stage::Visitor {
public:
  double minZ = 0;
  Depth(const ImagePainter::VisualSettings &vs) : Visitor(vs) {}
  void onImage(const Stage::Player &player) override {
    minZ = std::min(minZ, player.m_z);
  }
  void onRasterImage(TRasterImage *, const Stage::Player &) override {}
  void enableMask() override {}
  void disableMask() override {}
  void beginMask() override {}
  void endMask() override {}
};

void visitFrame(Stage::Visitor &visitor, ToonzScene *scene, int row,
                const ViewerPicture::Options &options) {
  Stage::VisitArgs args;
  args.m_scene = scene;
  args.m_xsh   = scene->getXsheet();
  args.m_row   = row;
  args.m_col   = options.column;
  const OnionSkinMask noOnionSkin;
  args.m_osm = &noOnionSkin;
  Stage::visit(visitor, args);
}

bool draw3d(const TRaster32P &ras, ToonzScene *scene, int row,
            const ViewerPicture::Options &options) {
  TXsheet *xsh                          = scene->getXsheet();
  const ImagePainter::VisualSettings vs = visualSettings(options);

  Stage::VisitArgs args;
  args.m_scene    = scene;
  args.m_xsh      = xsh;
  args.m_row      = row;
  args.m_col      = options.column;
  args.m_camera3d = true;
  const OnionSkinMask noOnionSkin;
  args.m_osm = &noOnionSkin;

  Depth depth(vs);
  Stage::visit(depth, args);

  // the look's pixels are counted from the centre
  const auto drawOver = [&](const std::function<void(TCanvas &)> &paint) {
    return TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
      canvas.concat(
          TCanvasAffine::translation(0.5 * ras->getLx(), 0.5 * ras->getLy()));
      paint(canvas);
    });
  };

  if (!drawOver([&](TCanvas &canvas) {
        Viewer3D::drawBox(canvas, options.look, depth.minZ);
        if (!options.colorCard) return;
        canvas.concat(
            toCanvas(options.look.plane(0) * cameraPlacement(xsh, row)));
        TPixel32 color = scene->getProperties()->getBgColor();
        color.m        = 255;
        ViewerOverlay::drawColorCard(
            canvas, scene->getCurrentCamera()->getStageRect(), color);
      }))
    return false;

  ToonzScene::drawFrame(ras, options.look.plane(0), vs, false,
                        [&](Stage::RasterPainter &painter) {
                          painter.setLook(&options.look);
                          Stage::visit(painter, args);
                        });
  if (!options.camera) return true;

  const TStageObjectId id = xsh->getStageObjectTree()->getCurrentCameraId();
  const TAffine camera    = xsh->getPlacement(id, row);
  const double cameraZ    = xsh->getZ(id, row);
  const TRectD rect       = scene->getCurrentCamera()->getStageRect();
  const TPointD corners[4] = {camera * rect.getP00(), camera * rect.getP10(),
                              camera * rect.getP11(), camera * rect.getP01()};
  const double near = 1000 + cameraZ - 100;
  std::vector<double> planes(1, near);
  if (0 < near) planes.push_back(0);
  if (depth.minZ < near) planes.push_back(depth.minZ);
  return drawOver([&](TCanvas &canvas) {
    Viewer3D::drawCamera(canvas, options.look, corners, cameraZ, planes, false);
  });
}

}  // namespace

//-----------------------------------------------------------------------------

TAffine ViewerPicture::fitCamera(ToonzScene *scene, int row,
                                 const TDimension &size, double part) {
  const TRectD camera = cameraPlacement(scene->getXsheet(), row) *
                        scene->getCurrentCamera()->getStageRect();
  if (camera.getLx() <= 0 || camera.getLy() <= 0) return TAffine();
  const double scale =
      part * std::min(size.lx / camera.getLx(), size.ly / camera.getLy());
  return TScale(scale) *
         TTranslation(-0.5 * (camera.getP00() + camera.getP11()));
}

//-----------------------------------------------------------------------------

bool ViewerPicture::draw(const TRaster32P &ras, ToonzScene *scene, int row,
                         const Options &options) {
  if (!TVectorRasterizer::isAvailable()) return false;
  if (options.in3d) {
    ras->fill(options.background);
    return draw3d(ras, scene, row, options);
  }

  const Surroundings around(ras->getSize(), scene, row, options);
  ras->fill(options.background);
  if (!TVectorRasterizer::drawOnCanvas(
          ras, [&](TCanvas &canvas) { around.drawUnder(canvas); }))
    return false;

  ToonzScene::drawFrame(ras, options.view, visualSettings(options), false,
                        [&](Stage::RasterPainter &painter) {
                          visitFrame(painter, scene, row, options);
                        });

  return TVectorRasterizer::drawOnCanvas(
      ras, [&](TCanvas &canvas) { around.drawOver(canvas); });
}

//=============================================================================
// ViewerPicture::Kept

namespace {

int area(const TCanvasIRect &r) {
  return r.isEmpty() ? 0 : r.width() * r.height();
}

// The same pixels, not a copy of them.
TRaster32P window(const TRaster32P &ras, const TCanvasIRect &r) {
  return ras->extract(r.x0, r.y0, r.x1 - 1, r.y1 - 1);
}

// Calls paint() with bands of the rectangle, from several threads.
template <class Paint>
void inBands(const TCanvasIRect &rect, Paint paint) {
  if (rect.isEmpty()) return;
  TParallel::forRows(rect.y0, rect.y1, rect.width(), [&](int from, int to) {
    paint(TCanvasIRect(rect.x0, from, rect.x1, to));
  });
}

void copyRect(const TRaster32P &to, const TRaster32P &from,
              const TCanvasIRect &rect) {
  inBands(rect, [&](const TCanvasIRect &band) {
    TRop::copy(window(to, band), window(from, band));
  });
}

void fillRect(const TRaster32P &ras, const TCanvasIRect &rect,
              const TPixel32 &color) {
  inBands(rect,
          [&](const TCanvasIRect &band) { window(ras, band)->fill(color); });
}

// For a rectangle that is a large part of the view it pays to keep what is
// there from below the change and from above it.
const int kLarge = 16;  // a sixteenth
// Each is as large as the view.
const int kMaxLayers = 4;
// Nine pictures of 5120 x 2880, all there can be of half that size.
const std::size_t kMemoryLimit = std::size_t(512) << 20;

}  // namespace

struct ViewerPicture::Kept::Imp {
  TDimension m_size;
  TCanvasIRect m_all;

  // What m_base was drawn of; without m_isValid, nothing to go by
  bool m_isValid            = false;
  const ToonzScene *m_scene = nullptr;
  TAffine m_view;
  TPixel32 m_background;
  bool m_meshes = true;
  TCanvasTrace::Calls m_underCalls, m_overCalls;
  Stage::FrameParts m_parts;

  TRaster32P m_base;           // the whole picture but for the tool
  TRaster32P m_picture;        // and with it
  TRaster32P m_work, m_group;  // drawn on, nothing in them is kept; the
                               // second only if there are rasters
  TRaster32P m_under;          // the background, the table, the colour card:
  bool m_isUnderValid = false;  // made when a part is drawn again
  TCanvasIRect m_tool;         // where the tool drew the last time
  TCanvasIRect m_changed;

  // The scene's parts below the one that is worked on, put together; and
  // each raster above it, resampled
  Stage::FrameRange m_below;  // m_to of them
  TRaster32P m_belowFrame;
  std::map<int, TRaster32P> m_layers;

  std::size_t m_memoryLimit = kMemoryLimit;
  std::size_t memoryOf(int pictures) const {
    return std::size_t(m_size.lx) * m_size.ly * sizeof(TPixel32) * pictures;
  }
  int pictureCount() const;
  //! Whether there may be as many more as that.
  bool isRoomFor(int pictures) const {
    return memoryOf(pictureCount() + pictures) <= m_memoryLimit;
  }

  void resize(const TDimension &size);
  void forgetLayers();

  bool drawWhole(ToonzScene *scene, int row, const Options &options);
  bool update(ToonzScene *scene, int row, const Options &options,
              const Changes &changes, TCanvasIRect &changed);
};

void ViewerPicture::Kept::Imp::forgetLayers() {
  m_below      = Stage::FrameRange();
  m_below.m_to = 0;
  m_belowFrame = TRaster32P();
  m_layers.clear();
}

int ViewerPicture::Kept::Imp::pictureCount() const {
  int count = (int)m_layers.size();
  for (const TRaster32P &ras : {m_base, m_picture, m_work, m_group, m_under,
                                m_belowFrame, m_below.m_group})
    count += ras ? 1 : 0;
  return count;
}

void ViewerPicture::Kept::Imp::resize(const TDimension &size) {
  if (m_picture && m_size == size) return;
  m_size    = size;
  m_all     = toCanvas(TRect(size));
  m_isValid = false;
  m_tool    = TCanvasIRect();
  forgetLayers();
  m_group = m_under = TRaster32P();
  // the old ones first: not both at the same time
  for (TRaster32P *ras : {&m_base, &m_picture, &m_work}) *ras = TRaster32P();
  for (TRaster32P *ras : {&m_base, &m_picture, &m_work})
    *ras = TRaster32P(size);
}

bool ViewerPicture::Kept::Imp::drawWhole(ToonzScene *scene, int row,
                                         const Options &options) {
  m_isValid = false;
  forgetLayers();
  return ViewerPicture::draw(m_base, scene, row, options);
}

// Draws again what is different of m_base, which it puts into \p changed.
bool ViewerPicture::Kept::Imp::update(ToonzScene *scene, int row,
                                      const Options &options,
                                      const Changes &changes,
                                      TCanvasIRect &changed) {
  changed = m_all;
  // The 3D view, and what is left to OpenGL as ToonzScene::drawFrame() does
  if (options.in3d || !TVectorRasterizer::isSelected())
    return drawWhole(scene, row, options);

  const ImagePainter::VisualSettings vs = visualSettings(options);
  const bool sameView = m_isValid && m_scene == scene &&
                        m_view == options.view && m_meshes == options.meshes &&
                        m_background == options.background;
  int missing         = 0;
  enum End { Put, Leave };  // the rasters of the last group
  const auto visit = [&](const TRaster32P &target, Stage::FrameParts *parts,
                         Stage::FrameRange *range, End end) {
    Stage::RasterPainter painter(m_size, options.view, TRect(m_size), vs,
                                 false);
    painter.setTarget(target);
    painter.setDrawWhatItCan(!ToonzScene::hasGlFrameRenderer());
    painter.setParts(parts);
    painter.setRange(range);
    visitFrame(painter, scene, row, options);
    if (end == Put)
      painter.flushRasterImages();
    else
      painter.keepRasterImages();
    missing |= painter.missing();
    return !painter.hasTargetFailed();
  };

  // What is to be seen
  Stage::FrameParts parts;
  if (sameView && changes.image) {
    parts.m_before = &m_parts;
    parts.m_image  = changes.image;
    if (!changes.where.isEmpty()) {
      const TRectD where = (TTranslation(0.5 * m_size.lx, 0.5 * m_size.ly) *
                            options.view * changes.where)
                               .enlarge(3) *
                           convert(TRect(m_size));
      parts.m_where = TCanvasIRect(tfloor(where.x0), tfloor(where.y0),
                                   tceil(where.x1) + 1, tceil(where.y1) + 1);
      parts.m_where = intersectRects(parts.m_where, m_all);
      // nowhere in sight: any one pixel, for empty would be everywhere
      if (parts.m_where.isEmpty()) parts.m_where = TCanvasIRect(0, 0, 1, 1);
    }
  }
  if (!visit(m_work, &parts, nullptr, Put))
    return drawWhole(scene, row, options);

  const Surroundings around(m_size, scene, row, options);
  TCanvasTrace under(m_all), over(m_all);
  around.drawUnder(under);
  around.drawOver(over);

  // What is different of it
  const int count = parts.m_parts.size();
  bool sameKinds  = count == (int)m_parts.m_parts.size();
  for (int i = 0; sameKinds && i < count; ++i)
    sameKinds = parts.m_parts[i].m_kind == m_parts.m_parts[i].m_kind;
  int first = 0;  // the lowest part that has changed
  std::vector<bool> isSame(count, false);
  if (sameView && sameKinds) {
    changed = TCanvasTrace::difference(m_underCalls, under.calls());
    if (!changed.isEmpty()) m_isUnderValid = false;
    changed = uniteRects(changed,
                         TCanvasTrace::difference(m_overCalls, over.calls()));
    first   = count;
    for (int i = count - 1; i >= 0; --i) {
      const TCanvasIRect where =
          parts.m_parts[i].difference(m_parts.m_parts[i], m_all);
      isSame[i] = where.isEmpty();
      if (isSame[i]) continue;
      changed = uniteRects(changed, where);
      first   = i;
      m_layers.erase(i);
    }
  } else {
    forgetLayers();
    m_isUnderValid = false;
  }
  if (m_below.m_to > first) m_below.m_to = 0, m_below.m_isGroupOpen = false;

  parts.m_before = nullptr;
  m_parts        = std::move(parts);
  m_underCalls   = under.takeCalls();
  m_overCalls    = over.takeCalls();
  m_scene        = scene;
  m_view         = options.view;
  m_meshes       = options.meshes;
  m_background   = options.background;
  m_isValid      = true;
  if (changed.isEmpty()) return true;

  const bool isRaster = std::any_of(
      m_parts.m_parts.begin(), m_parts.m_parts.end(),
      [](const auto &part) { return part.m_kind == Stage::FramePart::Pixels; });
  if (!isRaster)
    m_group = TRaster32P();
  else if (!m_group)
    m_group = TRaster32P(m_size);

  if (sameView && sameKinds && area(changed) > area(m_all) / kLarge) {
    const int toKeepBelow =
        (m_belowFrame ? 0 : 1) + (isRaster && !m_below.m_group ? 1 : 0);
    if (m_below.m_to < first && isRoomFor(toKeepBelow)) {
      // the parts from the last ones below up to this one, on top of them
      Stage::FrameRange range = m_below;
      range.m_from            = m_below.m_to;
      range.m_to              = first;
      range.m_only            = TRect(m_size);
      if (!m_belowFrame) m_belowFrame = TRaster32P(m_size);
      if (isRaster && !range.m_group) range.m_group = TRaster32P(m_size);
      if (range.m_from == 0)
        fillRect(m_belowFrame, m_all, TPixel32::Transparent);
      visit(m_belowFrame, nullptr, &range, Leave);
      if (!range.m_isGroupOpen) range.m_group = TRaster32P();
      m_below = range;
    }
    for (int i = first + 1; i < count; ++i) {
      if (!isSame[i] || !m_parts.m_parts[i].m_canBeLayer || m_layers.count(i) ||
          (int)m_layers.size() >= kMaxLayers || !isRoomFor(1))
        continue;
      Stage::FrameRange range;
      range.m_from  = i;
      range.m_to    = i + 1;
      range.m_only  = TRect(m_size);
      range.m_group = TRaster32P(m_size);
      visit(m_work, nullptr, &range, Leave);
      if (range.m_isGroupOpen) m_layers[i] = range.m_group;
    }
  }

  // Around the scene, below it. To draw a part of that takes as long as to
  // draw all of it, which is a few large rectangles: it is drawn once.
  const bool isWhole   = area(changed) == area(m_all);
  const auto drawUnder = [&](const TRaster32P &ras) {
    fillRect(ras, m_all, options.background);
    TVectorRasterizer::drawOnCanvas(
        ras, [&](TCanvas &canvas) { around.drawUnder(canvas); });
  };
  if (isWhole)
    drawUnder(m_base);
  else {
    if (!m_under && isRoomFor(1)) m_under = TRaster32P(m_size);
    if (!m_under)
      drawUnder(m_work);
    else if (!m_isUnderValid) {
      drawUnder(m_under);
      m_isUnderValid = true;
    }
    copyRect(m_base, m_under ? m_under : m_work, changed);
  }

  // The scene, on a layer of its own as in ToonzScene::drawFrame()
  Stage::FrameRange range;
  range.m_from   = m_below.m_to;
  range.m_only   = fromCanvas(changed);
  range.m_group  = m_group;
  range.m_layers = &m_layers;
  if (range.m_from > 0) {
    copyRect(m_work, m_belowFrame, changed);
    if (m_below.m_isGroupOpen) copyRect(m_group, m_below.m_group, changed);
    range.m_isGroupOpen = m_below.m_isGroupOpen;
  } else
    fillRect(m_work, changed, TPixel32::Transparent);
  visit(m_work, nullptr, &range, Put);
  TRop::over(window(m_base, changed), window(m_work, changed));

  // Around it, above it
  if (!intersectRects(TCanvasTrace::bounds(m_overCalls), changed).isEmpty()) {
    if (!isWhole) copyRect(m_work, m_base, changed);
    TVectorRasterizer::drawOnCanvas(isWhole ? m_base : m_work,
                                    [&](TCanvas &canvas) {
                                      TCanvasPart part(canvas, changed);
                                      around.drawOver(part);
                                    });
    if (!isWhole) copyRect(m_base, m_work, changed);
  }
  if (missing) WithoutOpenGl::report(missing);
  return true;
}

//-----------------------------------------------------------------------------

ViewerPicture::Kept::Kept() : m_imp(new Imp) {}

ViewerPicture::Kept::~Kept() {}

bool ViewerPicture::Kept::draw(const TDimension &size, ToonzScene *scene,
                               int row, const Options &options,
                               const Changes &changes, const Paint &tool) {
  m_imp->m_changed = TCanvasIRect();
  if (!TVectorRasterizer::isAvailable()) return false;
  m_imp->resize(size);

  TCanvasIRect changed;
  if (!m_imp->update(scene, row, options, changes, changed)) return false;

  // The tool is drawn whole, every time: over what is below where it was
  changed = uniteRects(changed, m_imp->m_tool);
  copyRect(m_imp->m_picture, m_imp->m_base, changed);
  m_imp->m_tool = TCanvasIRect();
  if (tool)
    TVectorRasterizer::drawOnCanvas(m_imp->m_picture, [&](TCanvas &canvas) {
      TCanvasPart part(canvas, m_imp->m_all);
      part.save();
      part.concat(TCanvasAffine::translation(0.5 * size.lx, 0.5 * size.ly));
      tool(part);
      part.restore();
      m_imp->m_tool = part.touched();
    });
  m_imp->m_changed = uniteRects(changed, m_imp->m_tool);
  return true;
}

const TRaster32P &ViewerPicture::Kept::picture() const {
  return m_imp->m_picture;
}

TRect ViewerPicture::Kept::changed() const {
  return fromCanvas(m_imp->m_changed);
}

void ViewerPicture::Kept::setMemoryLimit(std::size_t bytes) {
  m_imp->m_memoryLimit = bytes;
  if (!m_imp->isRoomFor(0)) m_imp->forgetLayers();
}

std::size_t ViewerPicture::Kept::memory() const {
  return m_imp->memoryOf(m_imp->pictureCount());
}

void ViewerPicture::Kept::clear() {
  const std::size_t limit = m_imp->m_memoryLimit;
  m_imp.reset(new Imp);
  m_imp->m_memoryLimit = limit;
}
