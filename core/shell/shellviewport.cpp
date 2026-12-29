#include "shell/shellviewport.h"
#include "shell/shellapplication.h"

#include "tools/cursors.h"
#include "tools/tool.h"
#include "tools/toolcommandids.h"

#include "canvas/tcanvashittester.h"

#include "toonz/dpiscale.h"
#include "toonz/preferences.h"
#include "toonz/stage.h"
#include "toonz/stageobjectutil.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include "timage.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

double now() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

TCanvasAffine toCanvas(const TAffine &a) {
  return TCanvasAffine(a.a11, a.a12, a.a13, a.a21, a.a22, a.a23);
}

// how wide the letters are is all that a hit test asks of the text
class NoText final : public TToolPainter::Shell {
  TToolPainter::Shell *m_shell;

public:
  explicit NoText(TToolPainter::Shell *shell) : m_shell(shell) {}
  void drawText(TToolPainter &, const TPointD &, const std::string &) override {
  }
  double textWidth(const std::string &text) override {
    return m_shell ? m_shell->textWidth(text) : 0;
  }
};

}  // namespace

//-----------------------------------------------------------------------------

// What SceneViewer::showEvent() connects. The application was told first: it
// added its listeners when it was made.
class ShellViewport::Listeners {
  ShellViewport &m_v;
  int m_scene, m_frame, m_palette, m_object, m_onionSkin, m_level, m_xsheet,
      m_tool;

public:
  explicit Listeners(ShellViewport &v) : m_v(v) {
    ShellApplication &app = v.m_app;
    m_scene               = app.getCurrentScene()->addListener(
        [&v](const TSceneHandleCore::Notification &n) {
          if (n.event == TSceneHandleCore::Event::SceneSwitched)
            v.resetView(), v.invalidateAll();
          else if (n.event == TSceneHandleCore::Event::SceneChanged) {
            v.updateDpiScale();
            v.invalidateAll();
          }
        });
    m_frame =
        app.getCurrentFrame()->addListener([&v](TFrameHandleCore::Event e) {
          if (e == TFrameHandleCore::Event::IsPlayingStatusChanged) {
            // no tool works meanwhile
            v.invalidateToolStatus();
            v.invalidateAll();
          }
          if (e != TFrameHandleCore::Event::FrameSwitched) return;
          v.invalidateToolStatus();
          TTool *tool = v.currentTool();
          if (tool && tool->isEnabled()) {
            tool->setViewer(&v);
            tool->updateMatrix();
            tool->onEnter();
          }
          v.invalidateAll();
        });
    TPaletteHandleCore *palettes =
        app.getPaletteController()->getCurrentLevelPalette();
    m_palette = palettes->addListener(
        [&v, palettes](TPaletteHandleCore::Event e, bool isDragging) {
          if (e != TPaletteHandleCore::Event::ColorStyleChanged) return;
          // (what is undone may be of another palette than the current one)
          if (isDragging)
            v.invalidatePalette(palettes->getPalette());
          else
            v.invalidateAll();
        });
    m_object = app.getCurrentObject()->addListener(
        [&v](TObjectHandleCore::Event e, bool) {
          if (e == TObjectHandleCore::Event::ObjectSwitched)
            v.updateToolMatrix();
          else if (e == TObjectHandleCore::Event::ObjectChanged)
            v.invalidateAll();
        });
    m_onionSkin = app.getCurrentOnionSkin()->addListener(
        [&v](TOnionSkinMaskHandleCore::Event) { v.invalidateAll(); });
    m_level = app.getCurrentLevel()->addListener(
        [&v](TXshLevelHandleCore::Event e, TXshLevel *) {
          if (e == TXshLevelHandleCore::Event::XshLevelSwitched) {
            v.invalidateToolStatus();
            v.updateDpiScale();
            v.invalidateAll();
          } else if (e == TXshLevelHandleCore::Event::XshLevelChanged ||
                     e == TXshLevelHandleCore::Event::XshCanvasSizeChanged)
            v.invalidateAll();
        });
    m_xsheet = app.getCurrentXsheet()->addListener(
        [&v](TXsheetHandleCore::Event e, int) {
          if (e == TXsheetHandleCore::Event::XsheetChanged)
            v.updateToolMatrix();
          else if (e == TXsheetHandleCore::Event::XsheetSwitched)
            v.invalidateAll();
        });
    m_tool = app.getCurrentTool()->addListener(
        [&v](ToolHandleCore::Event e, const std::string &) {
          if (e == ToolHandleCore::Event::ToolSwitched) {
            v.invalidateToolStatus();
            v.updateDpiScale();
            v.invalidateAll();
          } else if (e == ToolHandleCore::Event::ToolChanged ||
                     e == ToolHandleCore::Event::ToolCursorTypeChanged) {
            if (TTool *tool = v.currentTool())
              v.m_host.setToolCursor(tool->getCursorId());
            // an option, dragged perhaps: of the scene only the drawing the
            // tool has is looked at now, and all of it when that is over
            v.invalidateTool();
            v.m_movedAt = now();
          }
        });
  }

  ~Listeners() {
    ShellApplication &app = m_v.m_app;
    app.getCurrentScene()->removeListener(m_scene);
    app.getCurrentFrame()->removeListener(m_frame);
    app.getPaletteController()->getCurrentLevelPalette()->removeListener(
        m_palette);
    app.getCurrentObject()->removeListener(m_object);
    app.getCurrentOnionSkin()->removeListener(m_onionSkin);
    app.getCurrentLevel()->removeListener(m_level);
    app.getCurrentXsheet()->removeListener(m_xsheet);
    app.getCurrentTool()->removeListener(m_tool);
  }
};

//-----------------------------------------------------------------------------

ShellViewport::ShellViewport(ShellApplication &app, Host &host)
    : m_app(app)
    , m_host(host)
    , m_dpiScale(1, 1)
    , m_tiles(host.tileStore(), [&host] { host.tilesAreReady(); })
    , m_toolLayer(host.tileStore()) {
  m_listeners.reset(new Listeners(*this));
  updateDpiScale();
}

ShellViewport::~ShellViewport() {
  m_listeners.reset();
  // a tool keeps the viewport it was used in
  if (TTool *tool = currentTool())
    if (tool->getViewer() == this) tool->setViewer(nullptr);
}

//-----------------------------------------------------------------------------

TTool *ShellViewport::currentTool() const {
  return m_app.getCurrentTool()->getTool();
}

void ShellViewport::updateDpiScale() {
  TTool *tool         = currentTool();
  TXshSimpleLevel *sl = m_app.getCurrentLevel()->getSimpleLevel();
  m_dpiScale = sl && tool ? getCurrentDpiScale(sl, tool->getCurrentFid())
                          : TPointD(1, 1);
}

void ShellViewport::updateToolMatrix() {
  TTool *tool = currentTool();
  if (tool && tool->isEnabled()) tool->updateMatrix();
  updateDpiScale();
  invalidateAll();
}

void ShellViewport::invalidateToolStatus() {
  TTool *tool = currentTool();
  int cursor  = ToolCursor::ForbiddenCursor;
  if (tool) {
    m_disabledReason = tool->updateEnabled();
    if (tool->isEnabled()) {
      cursor = tool->getCursorId();
      tool->setViewer(this);
      tool->updateMatrix();
    }
  }
  m_host.setToolCursor(cursor);
}

//-----------------------------------------------------------------------------
// The picture

void ShellViewport::invalidateAll() {
  m_what           = ViewerPicture::Tiles::All;
  m_changed        = TRectD();
  m_changedPalette = nullptr;
  m_host.redraw();
}

// What the tool draws, and perhaps its drawing somewhere
void ShellViewport::invalidateTool() {
  m_what = std::max(m_what, ViewerPicture::Tiles::Some);
  m_host.redraw();
}

// A colour is dragged: of the scene only the drawings that have it are looked
// at now, and all of it when that is over
void ShellViewport::invalidatePalette(const TPalette *palette) {
  if (m_what == ViewerPicture::Tiles::All) return;
  if (!palette || (m_changedPalette && m_changedPalette != palette))
    return invalidateAll();
  m_changedPalette = palette;
  invalidateTool();
  m_movedAt = now();
}

void ShellViewport::GLInvalidateAll() {
  if (!m_isDragging) return invalidateAll();
  // only its drawing, but anywhere; once more all when the button is up
  if (m_what != ViewerPicture::Tiles::All) m_isDrawingChanged = true;
  invalidateTool();
}

void ShellViewport::GLInvalidateRect(const TRectD &rect) {
  if (rect.isEmpty()) return invalidateAll();
  if (m_what == ViewerPicture::Tiles::All) return;
  m_changed += rect;
  invalidateTool();
}

void ShellViewport::resize(const TDimension &size, double devPixRatio) {
  if (m_size == size && m_devPixRatio == devPixRatio) return;
  // as many points of the scene in a point of the view on another screen
  if (m_devPixRatio != devPixRatio && m_size.lx > 0)
    m_view = TScale(devPixRatio / m_devPixRatio) * m_view;
  const bool isFirst = m_size.lx <= 0 || m_size.ly <= 0;
  m_size             = size;
  m_devPixRatio      = devPixRatio;
  if (isFirst)
    invalidateAll();
  else
    viewMoves(m_view, false);  // about the middle of the view
}

void ShellViewport::setText(TToolPainter::Shell *shell,
                            ViewerOverlay::TextPainter overlay) {
  m_toolText    = shell;
  m_overlayText = std::move(overlay);
  invalidateAll();
}

bool ShellViewport::isToolDrawn(const TTool *tool) const {
  TXshSimpleLevel *sl = m_app.getCurrentLevel()->getSimpleLevel();
  // also on a level that cannot be written (to show its hooks)
  return tool && (tool->isEnabled() || (sl && sl->isReadOnly()));
}

TAffine ShellViewport::toolDrawingMatrix(TTool *tool) const {
  TAffine aff = tool->getMatrix();
  if ((tool->getToolType() & TTool::LevelTool) &&
      !m_app.getCurrentObject()->isSpline())
    aff = aff * TScale(m_dpiScale.x, m_dpiScale.y);
  return aff;
}

bool ShellViewport::draw() {
  ToonzScene *scene = m_app.getCurrentScene()->getScene();
  if (!scene || m_size.lx <= 0 || m_size.ly <= 0) return false;
  TTool *tool = currentTool();
  if (tool) tool->setViewer(this);

  Preferences *preferences = Preferences::instance();
  ViewerPicture::Options options;
  options.view       = m_view;
  options.column     = m_app.getCurrentColumn()->getColumnIndex();
  options.table      = true;
  options.colorCard  = true;
  options.camera     = true;
  options.background = preferences->getViewerBgColor();
  options.tableColor = preferences->getTableColor();
  options.text       = m_overlayText;
  options.isPlaying  = m_app.getCurrentFrame()->isPlaying();
  if (!options.isPlaying || preferences->getOnionSkinDuringPlayback())
    options.onionSkin = m_app.getCurrentOnionSkin()->getOnionSkinMask();

  // Nothing of the scene is looked at while the view is moved; and once
  // when it stops, should something have changed without a word.
  double left = 0;
  if (m_movedAt > 0) {
    left = m_movedAt + m_pause - now();
    if (left <= 0) {
      if (!m_isZoomed) m_what = ViewerPicture::Tiles::All;
      m_movedAt  = 0;
      m_isZoomed = false;
    }
  }

  const ViewerPicture::Tiles::What what = m_what;
  ViewerPicture::Changes changes;
  TImageP image;
  if (what == ViewerPicture::Tiles::Some) {
    // a tool said where: in the drawing it works on, and in no other
    image         = tool ? tool->getImage(false) : TImageP();
    changes.image = image.getPointer();
    // (No test can tell what the flag is for: without it the empty rectangle
    // of a drawing that has changed everywhere would stay empty when it is
    // enlarged, and that means everywhere as well. It is here to say so.)
    if (!m_isDrawingChanged) changes.where = m_changed.enlarge(3);
    changes.palette = m_changedPalette;
  }
  m_isDrawingChanged = false;
  m_changedPalette   = nullptr;
  m_what    = ViewerPicture::Tiles::View;
  m_changed = TRectD();
  if (what != ViewerPicture::Tiles::View) m_busyAt = now();

  // the scene's, until a tool has its own
  m_pixelSize = m_devPixRatio / std::sqrt(std::abs(m_view.det()));

  // the tool's tiles are among those there may be
  m_tiles.setLimits(m_tileLimit - std::min(m_tileLimit, m_toolLayer.bytes()),
                    m_copyLimit);
  m_tiles.setPointer(TPointD(m_lastMove.x, m_size.ly - m_lastMove.y));
  if (!m_tiles.draw(m_size, scene, m_app.getCurrentFrame()->getFrame(), options,
                    what, changes, m_isZoomed))
    return false;
  if (m_tiles.places().empty()) m_tiles.finish();  // or there is nothing
  // with the picture: a stroke must not go before it is part of the drawing
  if (!m_tiles.isHeld()) drawTool();
  m_background = options.background;
  collect();
  if (m_slowColumns != m_tiles.slowColumns()) {
    m_slowColumns = m_tiles.slowColumns();
    m_host.columnsAreSlow(m_slowColumns);
  }
  if (left <= 0 && m_tiles.hasIdleWork()) {
    left = m_busyAt + m_idle - now();
    if (left <= 0) m_tiles.doIdleWork();
  }
  if (left > 0) m_host.redrawIn(left);
  return true;
}

void ShellViewport::drawTool() {
  TTool *tool = currentTool();
  m_toolLayer.draw(m_size, [&](TCanvas &canvas) {
    if (!isToolDrawn(tool)) return;
    TToolPainter::View view;
    view.devPixRatio = m_devPixRatio;
    view.shell       = m_toolText;
    TToolPainter painter(canvas, view);
    painter.concat(m_view);
    painter.concat(toolDrawingMatrix(tool));
    m_pixelSize = painter.pixelSize() * m_devPixRatio;
    tool->draw(painter);
  });
}

void ShellViewport::collect() {
  m_shown.clear();
  for (const auto &tile : m_tiles.places())
    m_shown.push_back({tile.id, 0, tile.aff, tile.isMoved});
  for (const auto &tile : m_toolLayer.places())
    m_shown.push_back(
        {tile.black, tile.white, TTranslation(convert(tile.corner)), true});
}

void ShellViewport::finish(bool andAround) {
  m_tiles.finish(andAround);
  drawTool();
  collect();
}

void ShellViewport::setGesture(ViewerPicture::Gesture gesture) {
  m_tiles.setGesture(gesture);
}

TRaster32P ShellViewport::readPixels(const TRect &rect) {
  // The scene as it is now: what is on screen may be about to change. (The
  // tiles may not have heard of it yet, or of another scene.)
  if (m_what != ViewerPicture::Tiles::View) draw();
  return m_tiles.read(rect);
}

int ShellViewport::pick(const TPointD &point) {
  TTool *tool = currentTool();
  if (!isToolDrawn(tool)) return -1;
  // the middle of the view, and the 3/8 of a pixel of the Qt application's
  const TAffine toDevice =
      TTranslation(0.375 + 0.5 * m_size.lx, 0.375 + 0.5 * m_size.ly) * m_view *
      toolDrawingMatrix(tool);
  TCanvasHitTester canvas(TCanvasIRect(0, 0, m_size.lx, m_size.ly),
                          toCanvas(toDevice), TCanvasPoint(point.x, point.y),
                          5);
  NoText text(m_toolText);
  {
    TToolPainter::View view;
    view.devPixRatio = m_devPixRatio;
    view.shell       = &text;
    TToolPainter painter(canvas, view);
    tool->draw(painter);
  }
  return canvas.hit();
}

//-----------------------------------------------------------------------------
// How the scene is looked at

TPointD ShellViewport::devicePos(const TMouseEvent &event) const {
  return m_devPixRatio * event.mousePos();
}

// from device pixels, y down from the top left corner
TPointD ShellViewport::deviceToWorld(const TPointD &pos) const {
  return m_view.inv() *
         TPointD(pos.x - m_size.lx / 2.0, -pos.y + m_size.ly / 2.0);
}

TPointD ShellViewport::winToWorld(const TPointD &winPos) const {
  return deviceToWorld(TPointD(winPos.x, m_size.ly - winPos.y));
}

TPointD ShellViewport::worldToPos(const TPointD &worldPos) const {
  return m_view * worldPos + TPointD(m_size.lx * 0.5, m_size.ly * 0.5);
}

TPointD ShellViewport::toolPos(TTool *tool, const TPointD &pos) const {
  TPointD p = tool->getMatrix().inv() * deviceToWorld(pos);
  if ((tool->getToolType() & TTool::LevelTool) &&
      !m_app.getCurrentObject()->isSpline()) {
    p.x /= m_dpiScale.x;
    p.y /= m_dpiScale.y;
  }
  return p;
}

void ShellViewport::setViewMatrix(const TAffine &view) {
  m_view = view;
  settle();
}

void ShellViewport::settle() {
  // the scene is looked at once more when a pan is over
  if (m_movedAt > 0 && !m_isZoomed) m_what = ViewerPicture::Tiles::All;
  m_movedAt  = 0;
  m_isZoomed = false;
  m_panLeft  = TPointD();
  m_host.redraw();
}

void ShellViewport::viewMoves(const TAffine &view, bool isPan) {
  m_view    = view;
  m_movedAt = m_busyAt = now();
  if (!isPan) {
    m_isZoomed = true;
    m_panLeft  = TPointD();
  }
  m_host.redraw();
}

void ShellViewport::pan(const TPointD &delta) {
  // by whole pixels, or every tile would have to be drawn again
  m_panLeft += TPointD(delta.x, -delta.y);
  const TPointD by(tround(m_panLeft.x), tround(m_panLeft.y));
  if (by == TPointD()) return;
  m_panLeft -= by;
  viewMoves(TTranslation(by) * m_view, true);
}

void ShellViewport::zoom(const TPointD &center, double factor) {
  if (factor == 1.0) return;
  const double scale2 = std::abs(m_view.det());
  if ((scale2 >= 100000 && factor > 1) ||
      (scale2 <= 0.001 * 0.05 && factor < 1))
    return;
  const TPointD delta(center.x - m_size.lx * 0.5, center.y - m_size.ly * 0.5);
  viewMoves(
      TTranslation(delta) * TScale(factor) * TTranslation(-delta) * m_view,
      false);
}

void ShellViewport::rotate(const TPointD &center, double angle) {
  if (angle == 0) return;
  m_rotation += angle;
  viewMoves(TRotation(m_view * center, angle) * m_view, false);
}

// 1 / SceneViewer::getDpiFactor(): a pixel of the camera's, or of the level's
// if the preferences say so, on one of the screen's
double ShellViewport::actualSizeFactor() const {
  Preferences *preferences = Preferences::instance();
  double dpi =
      m_app.getCurrentScene()->getScene()->getCurrentCamera()->getDpi().x;
  if (preferences->getPixelsOnly())
    dpi = Stage::standardDpi;
  else if (preferences->isActualPixelViewOnSceneEditingModeEnabled()) {
    TXshSimpleLevel *sl = m_app.getCurrentLevel()->getSimpleLevel();
    if (sl && sl->getType() != PLI_XSHLEVEL && sl->getDpi() != TPointD())
      dpi = sl->getDpi().x;
  }
  return dpi / Stage::inch;
}

// the camera's box seen from the view's middle, in device pixels
TRectD ShellViewport::cameraOnView() const {
  TXsheet *xsh    = m_app.getCurrentXsheet()->getXsheet();
  const int frame = m_app.getCurrentFrame()->getFrame();
  TStageObject *camera =
      xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
  const TAffine aff = m_view * camera->getPlacement(frame) *
                      TScale((1000 + camera->getZ(frame)) / 1000);
  return aff * m_app.getCurrentScene()
                   ->getScene()
                   ->getCurrentCamera()
                   ->getStageRect();
}

TRectD ShellViewport::getCameraRect() const {
  if (!m_app.getCurrentScene()->getScene()) return TRectD();
  return cameraOnView();
}

void ShellViewport::resetZoom() {
  const TPointD at(m_view.a13, m_view.a23);
  TAffine aff = TScale(actualSizeFactor()) * TRotation(m_rotation);
  aff.a13     = at.x;
  aff.a23     = at.y;
  setViewMatrix(aff);
}

void ShellViewport::fitToCamera() {
  if (!m_app.getCurrentScene()->getScene() || m_size.lx <= 0 || m_size.ly <= 0)
    return;
  m_rotation          = 0;
  m_panLeft           = TPointD();
  m_view              = TScale(actualSizeFactor());
  const TRectD camera = cameraOnView();
  // in whole pixels, as SceneViewer: the same view at the same size
  const TPointD middle = 0.5 * (camera.getP00() + camera.getP11());
  pan(TPointD(int(-middle.x), int(middle.y)));
  const double ratio =
      std::min(m_size.lx / camera.getLx(), m_size.ly / camera.getLy());
  zoom(TPointD((m_size.lx - 1) / 2, (m_size.ly - 1) / 2), ratio);
  settle();
}

void ShellViewport::resetView() {
  fitToCamera();
  zoom(TPointD((m_size.lx - 1) / 2, (m_size.ly - 1) / 2), 0.95);
  settle();
}

TRectD ShellViewport::getGeometry() const {
  TTool *tool = currentTool();
  if (!tool) return TRectD();
  return TRectD(toolPos(tool, TPointD(0, 0)),
                toolPos(tool, TPointD(m_size.lx, m_size.ly)));
}

//-----------------------------------------------------------------------------
// The pointer

void ShellViewport::enter() {
  if (m_isInside) return;
  m_isInside = true;
  updateDpiScale();
  invalidateToolStatus();
  TTool *tool = currentTool();
  if (tool && tool->isEnabled()) {
    tool->setViewer(this);
    tool->updateMatrix();
    tool->onEnter();
  }
  m_host.takeFocus();
  invalidateTool();
}

void ShellViewport::leave() {
  if (!m_isInside) return;
  m_isInside  = false;
  TTool *tool = currentTool();
  if (tool && tool->isEnabled()) tool->onLeave();
  invalidateTool();
}

void ShellViewport::press(const TMouseEvent &event) {
  // a button pressed while another is down ends what that one did
  if (m_button != TMouseEvent::NoButton) {
    TMouseEvent before = event;
    before.m_button    = m_button;
    release(before);
  }
  if (m_isPressed) return;
  m_isPressed  = true;
  m_isOnStroke = false;
  m_pos        = devicePos(event);
  m_hasPos     = true;
  m_button     = event.button();

  // a middle button while the pen is down
  if (event.isTablet() && m_button == TMouseEvent::MiddleButton &&
      event.isLeftButtonPressed())
    return;

  TTool *tool = currentTool();
  if (!tool || !tool->isEnabled()) return;
  tool->setViewer(this);
  if (m_button == TMouseEvent::LeftButton && tool->preLeftButtonDown()) {
    // the drawing it made may have given the current tool to another kind
    tool = currentTool();
    if (!tool || !tool->isEnabled()) return;
    tool->setViewer(this);
  }

  const TPointD pos = toolPos(tool, m_pos);
  if (m_button == TMouseEvent::LeftButton) {
    m_app.getCurrentTool()->setToolBusy(true);
    tool->setCanUndo(false);
    tool->leftButtonDown(pos, event);
  } else if (m_button == TMouseEvent::RightButton)
    tool->rightButtonDown(pos, event);
}

void ShellViewport::move(const TMouseEvent &event) {
  // the button came up where nobody told us
  if (m_button != TMouseEvent::NoButton &&
      event.buttons() == TMouseEvent::NoButton) {
    TMouseEvent before = event;
    before.m_button    = m_button;
    release(before);
  }
  const TPointD pos = devicePos(event);
  m_lastMove        = pos;

  if (event.buttons() & TMouseEvent::MiddleButton) {
    if (m_hasPos) pan(pos - m_pos);
    m_pos    = pos;
    m_hasPos = true;
    return;
  }
  if (m_button != TMouseEvent::NoButton && m_button != TMouseEvent::LeftButton)
    return;

  TTool *tool = currentTool();
  if (!tool || !tool->isEnabled()) return;

  // the pen was lifted: some send that as a move without pressure. (At the
  // start of a stroke there may be none yet.)
  if (event.isTablet() && m_button == TMouseEvent::LeftButton && m_isOnStroke &&
      event.m_pressure == 0) {
    TMouseEvent end = event;
    end.m_button    = TMouseEvent::LeftButton;
    release(end);
    return;
  }

  tool->setViewer(this);
  const TPointD p = toolPos(tool, pos);
  if (m_button == TMouseEvent::LeftButton) {
    m_isDragging = tool->getName() == T_Selection;
    tool->leftButtonDrag(p, event);
    if (m_isDragging) m_isAllAfterDrag = true;
    m_isDragging = false;
    m_isOnStroke = true;
  } else
    tool->mouseMove(p, event);
  m_host.setToolCursor(tool->getCursorId());
  m_pos    = pos;
  m_hasPos = true;
}

void ShellViewport::release(const TMouseEvent &event) {
  if (!m_isPressed) return;
  m_isPressed = false;
  if (m_isAllAfterDrag) invalidateAll();
  m_isAllAfterDrag = false;

  TTool *tool = currentTool();
  if (!tool || !tool->isEnabled()) {
    if (!m_disabledReason.empty() && m_button == TMouseEvent::LeftButton) {
      m_button = TMouseEvent::NoButton;  // before the question is on screen
      m_hasPos = false;
      m_host.toolIsDisabled(m_disabledReason);
      return;
    }
  }
  if (m_button != event.button()) return;

  m_hasPos = false;
  if (tool && tool->isEnabled()) {
    tool->setViewer(this);
    if (m_button == TMouseEvent::LeftButton) {
      tool->leftButtonUp(toolPos(tool, devicePos(event)), event);
      m_app.getCurrentTool()->setToolBusy(false);
      tool->setCanUndo(true);
    }
  }
  m_button     = TMouseEvent::NoButton;
  m_isOnStroke = false;
}

void ShellViewport::doubleClick(const TMouseEvent &event) {
  TTool *tool = currentTool();
  if (!tool || !tool->isEnabled() || event.button() != TMouseEvent::LeftButton)
    return;
  tool->setViewer(this);
  tool->leftButtonDoubleClick(toolPos(tool, devicePos(event)), event);
}

//-----------------------------------------------------------------------------
// The keys

bool ShellViewport::wantsKey(const TKeyEvent &event) const {
  TTool *tool = currentTool();
  if (!tool) return false;
  if (tool->isDragging()) return true;  // no commands while it works
  if (!tool->isEnabled()) return false;
  return (tool->getName() == T_Type && tool->isActive()) ||
         tool->isEventAcceptable(event);
}

// some tools have another cursor while a modifier is held
void ShellViewport::sendModifiers(const TKeyEvent &key) {
  TTool *tool = currentTool();
  TMouseEvent event;
  event.setModifiers(key.isShiftPressed(),
                     (key.m_modifiers & TKeyEvent::AltModifier) != 0,
                     key.isCtrlPressed());
  event.m_mousePos = (1 / m_devPixRatio) * m_lastMove;
  event.m_pos      = TPointD(m_lastMove.x, m_size.ly - 1 - m_lastMove.y);
  tool->mouseMove(toolPos(tool, m_lastMove), event);
  m_host.setToolCursor(tool->getCursorId());
}

bool ShellViewport::keyDown(const TKeyEvent &event, bool isRepeat) {
  TTool *tool         = currentTool();
  const int key       = event.key();
  const bool isTyping = tool && tool->isEnabled() &&
                        tool->getName() == T_Type && tool->isActive();

  if (key == ' ' && !isTyping && !event.hasModifiers()) {
    if (!isRepeat && m_toolBeforeSpace.empty() &&
        m_button == TMouseEvent::NoButton) {
      ToolHandleCore *tools = m_app.getCurrentTool();
      m_toolBeforeSpace     = tools->getRequestedToolName();
      tools->setTool(T_Hand);
    }
    return true;
  }

  if (!tool || !tool->isEnabled()) return false;
  tool->setViewer(this);
  if (key == TKeyEvent::Key_Shift || key == TKeyEvent::Key_Control ||
      key == TKeyEvent::Key_Alt || key == TKeyEvent::Key_AltGr)
    sendModifiers(event);
  if (key == TKeyEvent::Key_Meta) return false;
  const bool isDone = tool->keyDown(event);
  invalidateTool();
  return isDone;
}

void ShellViewport::keyUp(const TKeyEvent &event) {
  if (event.key() == ' ' && !m_toolBeforeSpace.empty()) {
    const std::string before = m_toolBeforeSpace;
    m_toolBeforeSpace.clear();
    // a pan with the button still down ends here
    if (m_button == TMouseEvent::LeftButton) {
      TMouseEvent end;
      end.m_button   = TMouseEvent::LeftButton;
      end.m_mousePos = (1 / m_devPixRatio) * m_lastMove;
      end.m_pos      = TPointD(m_lastMove.x, m_size.ly - 1 - m_lastMove.y);
      release(end);
    }
    m_app.getCurrentTool()->setTool(before);
    return;
  }
  TTool *tool = currentTool();
  if (!tool || !tool->isEnabled()) return;
  const int key = event.key();
  if (key == TKeyEvent::Key_Shift || key == TKeyEvent::Key_Control ||
      key == TKeyEvent::Key_Alt || key == TKeyEvent::Key_AltGr) {
    tool->setViewer(this);
    sendModifiers(event);
  }
}
