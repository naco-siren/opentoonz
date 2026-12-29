#pragma once

#ifndef SHELLVIEWPORT_H
#define SHELLVIEWPORT_H

// The canvas of a native shell without its window (section 7 of
// doc/nexttoonz_native_shell_tools.md): how the scene is looked at, what the
// pointer and the keys do to the current tool, and the picture to be shown.
// The rules are those of the Qt application's SceneViewer
// (toonz/sources/toonz/sceneviewer.cpp, sceneviewerevents.cpp), without the
// preview, the 3D view, the rulers, flipping, onion skin comparison and
// scrubbing. The two are to become one once the native application has
// caught up.
//
// Everything on the main thread.

#include "tools/toolevents.h"
#include "tools/toolviewport.h"

#include "toonz/viewer/toollayer.h"
#include "toonz/viewer/toolpainter.h"
#include "toonz/viewer/viewertiles.h"

#include <memory>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ShellApplication;
class TPalette;
class TTool;

class DVAPI ShellViewport final : public TToolViewport {
public:
  //! The view it is shown in.
  class DVAPI Host {
  public:
    virtual ~Host() {}
    //! The picture is another: call draw() before the screen's next refresh.
    //! Called as often as something changes.
    virtual void redraw() = 0;
    //! The same, once, when so much time has passed.
    virtual void redrawIn(double seconds) = 0;
    //! The same, called by other threads.
    virtual void tilesAreReady() = 0;
    //! Where the picture's tiles are kept. As long as the viewport lives.
    virtual ViewerPicture::TileStore &tileStore() = 0;
    //! These columns are too large to be copied: with them in view every
    //! change waits until they are drawn. None: no longer.
    virtual void columnsAreSlow(const std::vector<int> &columns) {}
    //! One of ToolCursor's (tools/cursors.h).
    virtual void setToolCursor(int id) {}
    //! The keys go to the view from now on.
    virtual void takeFocus() {}
    virtual void resetInputMethod() {}
    //! The tool did not do what the user pressed for, and why.
    virtual void toolIsDisabled(const std::wstring &reason) {}
  };

  ShellViewport(ShellApplication &app, Host &host);
  ~ShellViewport();
  ShellViewport(const ShellViewport &)            = delete;
  ShellViewport &operator=(const ShellViewport &) = delete;

  //! Of the view, in device pixels, and how many of them a point has.
  void resize(const TDimension &size, double devPixRatio);
  TDimension size() const { return m_size; }

  // The picture

  //! The letters of what is drawn: for the tools, and around the scene.
  //! \p shell must live as long as this.
  void setText(TToolPainter::Shell *shell, ViewerOverlay::TextPainter overlay);
  //! What the tiles may take, and what is needed to draw them
  //! (ViewerPicture::Tiles).
  void setMemoryLimits(std::size_t tileBytes, std::size_t copyBytes) {
    m_tileLimit = tileBytes;
    m_copyLimit = copyBytes;
  }
  std::size_t tileMemory() const {
    return m_tiles.tileBytes() + m_toolLayer.bytes();
  }
  std::size_t copyMemory() const { return m_tiles.copyBytes(); }
  //! Draws what has changed since the last time, or has it drawn. False:
  //! nothing to show.
  bool draw();
  //! What the picture is put together from, one over the other on
  //! background().
  struct Shown {
    int id;  //!< In Host::tileStore().
    //! 0, and the tile is opaque; or it is the tool's: \p id is what it draws
    //! on black and this what it draws on white. On what is d there comes
    //! id (1 - d) + onWhite d.
    int onWhite;
    TAffine aff;   //!< From its pixels to the view's, both from bottom left.
    bool isMoved;  //!< By whole pixels, and nothing else.
  };
  const std::vector<Shown> &shown() const { return m_shown; }
  TPixel32 background() const { return m_background; }
  //! Something in view is still being drawn.
  bool isBusy() const { return m_tiles.isBusy(); }
  //! What is shown is of before: the next picture comes all at once.
  bool isHeld() const { return m_tiles.isHeld(); }
  //! Waits for it.
  void finish(bool andAround = false);  // (those next to the view too)

  void setGesture(ViewerPicture::Gesture gesture);
  ViewerPicture::Gesture gesture() const { return m_tiles.gesture(); }

  // How the scene is looked at

  void setViewMatrix(const TAffine &view);
  void resetView();  //!< The whole camera, with some room around it.
  void fitToCamera();
  void resetZoom();  //!< Actual size.
  //! No more zooming or turning for now: the next picture is a clear one.
  //! (Without that it is a little later.)
  void settle();
  //! Without another step for so many seconds the view is no longer being
  //! moved; and nothing has changed for so long: time for what may be needed
  //! later. For the tests, which may be slower than the eye.
  void setPause(double seconds = 0.08, double idle = 0.25) {
    m_pause = seconds;
    m_idle  = idle;
  }

  // The pointer. TMouseEvent as the tools get it: m_mousePos in points from
  // the top left, m_pos in device pixels from the bottom left.

  void enter();
  void leave();
  void press(const TMouseEvent &event);
  void move(const TMouseEvent &event);
  void release(const TMouseEvent &event);
  void doubleClick(const TMouseEvent &event);

  // The keys

  //! The tool wants this key before the menus' shortcuts see it.
  bool wantsKey(const TKeyEvent &event) const;
  //! False: nobody here wanted it.
  bool keyDown(const TKeyEvent &event, bool isRepeat = false);
  void keyUp(const TKeyEvent &event);

  // TToolViewport

  double getPixelSize() const override { return m_pixelSize; }
  double getDevPixRatio() const override { return m_devPixRatio; }
  void invalidateAll() override;
  void GLInvalidateAll() override;
  void GLInvalidateRect(const TRectD &rect) override;
  void invalidateToolStatus() override;
  TAffine getViewMatrix() const override { return m_view; }
  int posToColumnIndex(const TPointD &p, double distance,
                       bool includeInvisible = true) const override {
    return -1;  // not in this shell yet, as the two below
  }
  void posToColumnIndexes(const TPointD &p, std::vector<int> &indexes,
                          double distance,
                          bool includeInvisible = true) const override {}
  int posToRow(const TPointD &p, double distance, bool includeInvisible = true,
               bool currentColumnOnly = false) const override {
    return -1;
  }
  TPointD worldToPos(const TPointD &worldPos) const override;
  int pick(const TPointD &point) override;
  TPointD winToWorld(const TPointD &winPos) const override;
  void pan(const TPointD &delta) override;
  void zoom(const TPointD &center, double scaleFactor) override;
  void rotate(const TPointD &center, double angle) override;
  void rotate3D(double dPhi, double dTheta) override {}
  bool is3DView() const override { return false; }
  bool getIsFlippedX() const override { return false; }
  bool getIsFlippedY() const override { return false; }
  double projectToZ(const TPointD &delta) override { return 0; }
  TPointD getDpiScale() const override { return m_dpiScale; }
  int getVGuideCount() override { return 0; }
  int getHGuideCount() override { return 0; }
  double getHGuide(int index) override { return 0; }
  double getVGuide(int index) override { return 0; }
  void resetInputMethod() override { m_host.resetInputMethod(); }
  void setFocus() override { m_host.takeFocus(); }
  TRectD getGeometry() const override;
  TRectD getCameraRect() const override;
  TRaster32P readPixels(const TRect &rect) override;

private:
  class Listeners;

  ShellApplication &m_app;
  Host &m_host;
  std::unique_ptr<Listeners> m_listeners;

  TDimension m_size;
  double m_devPixRatio = 1;
  TAffine m_view;
  double m_rotation = 0;
  TPointD m_dpiScale;
  double m_pixelSize = 1;

  ViewerPicture::Tiles m_tiles;
  ViewerPicture::ToolLayer m_toolLayer;
  std::vector<Shown> m_shown;
  TPixel32 m_background;
  std::vector<int> m_slowColumns;
  std::size_t m_tileLimit           = std::size_t(288) << 20;
  std::size_t m_copyLimit           = std::size_t(256) << 20;
  ViewerPicture::Tiles::What m_what = ViewerPicture::Tiles::All;
  TRectD m_changed;  // in the scene's coordinates, when not all
  const TPalette *m_changedPalette = nullptr;  // and this one's colours
  // The selection tool is being told of a drag: what it asks for is about its
  // drawing, and there it can be anywhere
  bool m_isDragging = false, m_isDrawingChanged = false;
  bool m_isAllAfterDrag = false;
  // the view: when it was last moved, and whether by more than a pan
  double m_movedAt = 0;
  double m_pause = 0.08, m_idle = 0.25;
  bool m_isZoomed  = false;
  double m_busyAt  = 0;  // when it, or the scene, last changed
  TPointD m_panLeft;  // what no whole pixel has come of yet
  TToolPainter::Shell *m_toolText = nullptr;
  ViewerOverlay::TextPainter m_overlayText;

  bool m_isInside   = false;
  bool m_isPressed  = false;
  bool m_isOnStroke = false;  // the pen has moved since it was pressed
  TMouseEvent::Button m_button = TMouseEvent::NoButton;
  TPointD m_pos;       // where the last event was, device pixels, y down
  TPointD m_lastMove;  // the same, of any move
  bool m_hasPos = false;
  std::wstring m_disabledReason;
  std::string m_toolBeforeSpace;

  TTool *currentTool() const;
  bool isToolDrawn(const TTool *tool) const;
  TAffine toolDrawingMatrix(TTool *tool) const;
  TPointD devicePos(const TMouseEvent &event) const;
  TPointD deviceToWorld(const TPointD &pos) const;
  TPointD toolPos(TTool *tool, const TPointD &devicePos) const;
  void updateDpiScale();
  void invalidateTool();
  void invalidatePalette(const TPalette *palette);
  void viewMoves(const TAffine &view, bool isPan);
  void drawTool();
  void collect();
  void updateToolMatrix();
  void sendModifiers(const TKeyEvent &event);
  double actualSizeFactor() const;
  TRectD cameraOnView() const;
};

#endif
