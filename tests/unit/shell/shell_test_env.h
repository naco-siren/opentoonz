#pragma once

#ifndef SHELL_TEST_ENV_H
#define SHELL_TEST_ENV_H

// A native shell without a window: what stands for the window writes down
// what it is asked and told.

#include "shell/shellapplication.h"
#include "shell/shelldocument.h"
#include "shell/shellviewport.h"

#include "tools/cursors.h"
#include "tools/tool.h"
#include "tools/toolcommandids.h"

#include "toonz/preferences.h"
#include "toonz/preferencesitemids.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"

#include "tfilepath.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace nt {
class Engine;
}

namespace shell_test {

// shell_test_main.cpp
nt::Engine *engine();
TFilePath scratch();  //!< a folder of this process's, removed at its end
TFilePath project();  //!< a copy of the reference project in it

class DocumentHost final : public ShellDocument::Host {
public:
  Answer answer = Answer::Cancel;
  bool isToGoOn = false;
  TFilePath saveTo;  // none: the panel is dismissed
  int asked = 0, askedToGoOn = 0, askedWhere = 0;
  std::vector<std::wstring> told;

  Answer askToSave(const std::wstring &) override { return ++asked, answer; }
  bool askToContinue(const std::wstring &) override {
    return ++askedToGoOn, isToGoOn;
  }
  bool askWhereToSave(TFilePath &path) override {
    ++askedWhere;
    path = saveTo;
    return !saveTo.isEmpty();
  }
  void tell(const std::wstring &message) override { told.push_back(message); }
  Recovery recovery = Recovery::Later;
  std::vector<std::wstring> offered;
  std::time_t offeredTime = 0;
  Recovery askToRecover(const std::wstring &name, std::time_t when) override {
    offered.push_back(name);
    offeredTime = when;
    return recovery;
  }
};

//! Instead of the graphics card.
class TilesInMemory final : public ViewerPicture::TileStore {
  std::mutex m_mutex;
  std::map<int, TRaster32P> m_tiles;

public:
  std::atomic<int> made{0};  //!< Of the scene's.
  int changed = 0;

  void make(int id, const TRaster32P &pixels) override {
    if (id > 0) ++made;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_tiles[id] = pixels->clone();
  }
  void change(int id, const TRect &where, const TRaster32P &pixels) override {
    if (id > 0) ++changed;
    TRaster32P(tile(id)->extract(where.x0, where.y0, where.x1, where.y1))
        ->copy(pixels->extract(where.x0, where.y0, where.x1, where.y1));
  }
  void drop(int id) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_tiles.erase(id);
  }
  TRaster32P tile(int id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_tiles.at(id);
  }

  //! What is on the screen, the tiles that are not on whole pixels as near
  //! as that goes.
  TRaster32P picture(const ShellViewport &viewport) {
    TRaster32P all(viewport.size());
    all->fill(viewport.background());
    for (const ShellViewport::Shown &shown : viewport.shown()) put(all, shown);
    return all;
  }
  void put(const TRaster32P &all, const ShellViewport::Shown &shown) {
    const TRaster32P from  = tile(shown.id),
                     white = shown.onWhite ? tile(shown.onWhite) : from;
    const TAffine back     = shown.aff.inv();
    const TRectD box = shown.aff * TRectD(0, 0, from->getLx(), from->getLy());
    for (int y = std::max(0, tfloor(box.y0));
         y < std::min(all->getLy(), tceil(box.y1)); ++y)
      for (int x = std::max(0, tfloor(box.x0));
           x < std::min(all->getLx(), tceil(box.x1)); ++x) {
        const TPointD on = back * TPointD(x + 0.5, y + 0.5);
        const TPoint at(tfloor(on.x), tfloor(on.y));
        if (!from->getBounds().contains(at)) continue;
        TPixel32 &d        = all->pixels(y)[x];
        const TPixel32 &p  = from->pixels(at.y)[at.x],
                       &q  = white->pixels(at.y)[at.x];
        const auto between = [&](int black, int white, int below) {
          if (!shown.onWhite) return TPixel32::Channel(black);
          return TPixel32::Channel(
              (black * (255 - below) + white * below + 127) / 255);
        };
        d = TPixel32(between(p.r, q.r, d.r), between(p.g, q.g, d.g),
                     between(p.b, q.b, d.b));
      }
  }
};

class ViewportHost final : public ShellViewport::Host {
public:
  TilesInMemory tiles;
  int redraws = 0, cursor = -1;
  double nextRedraw = 0;
  std::atomic<int> ready{0};
  std::vector<int> slow;
  std::vector<std::wstring> disabled;
  void forget() {
    redraws    = 0;
    cursor     = -1;
    nextRedraw = 0;
    ready      = 0;
    disabled.clear();
  }
  void redraw() override { ++redraws; }
  void redrawIn(double seconds) override { nextRedraw = seconds; }
  void tilesAreReady() override { ++ready; }
  ViewerPicture::TileStore &tileStore() override { return tiles; }
  void columnsAreSlow(const std::vector<int> &columns) override {
    slow = columns;
  }
  void setToolCursor(int id) override { cursor = id; }
  void toolIsDisabled(const std::wstring &reason) override {
    disabled.push_back(reason);
  }
};

class ShellTest : public ::testing::Test {
public:
  static const int Lx = 640, Ly = 480;

  // for the whole process, as in a program: the tools keep them
  struct Shell {
    ShellApplication app;
    DocumentHost documentHost;
    ViewportHost viewportHost;
    ShellDocument document;
    ShellViewport viewport;
    Shell()
        : document(app, *engine(), documentHost), viewport(app, viewportHost) {
      viewport.resize(TDimension(Lx, Ly), 1);
    }
  };
  static Shell &shell() {
    static Shell *s = new Shell;
    return *s;
  }
  ShellApplication &app   = shell().app;
  ShellDocument &document = shell().document;
  ShellViewport &viewport = shell().viewport;
  DocumentHost &asked     = shell().documentHost;
  ViewportHost &window    = shell().viewportHost;

  void SetUp() override {
    asked = DocumentHost();
    window.forget();
    asked.answer = DocumentHost::Answer::DontSave;
    viewport.resize(TDimension(Lx, Ly), 1);
    // (ctest starts a process for each test, the iPad one for all of them)
    viewport.setPause();
    viewport.setGesture(ViewerPicture::Gesture::Sharpen);
    app.getCurrentTool()->setTool(T_Hand);
    // what is drawn on an empty cell, unless a test wants another
    Preferences::instance()->setValue(DefLevelType, PLI_XSHLEVEL);
    ASSERT_TRUE(document.newScene());
    asked = DocumentHost();
  }

  //! When everything is drawn.
  TRaster32P picture() {
    viewport.finish();
    return window.tiles.picture(viewport);
  }

  TXsheet *xsheet() const { return app.getCurrentXsheet()->getXsheet(); }

  // the pointer, in points from the top left, as a window sends it
  TMouseEvent at(double x, double y,
                 TMouseEvent::Button button = TMouseEvent::NoButton,
                 int buttons                = TMouseEvent::NoButton) const {
    const double ratio = viewport.getDevPixRatio();
    TMouseEvent e;
    e.m_mousePos = TPointD(x, y);
    e.m_pos      = TPointD(x * ratio, viewport.size().ly - 1 - y * ratio);
    e.m_button   = button;
    e.m_buttons  = TMouseEvent::Buttons(buttons);
    return e;
  }
  void press(double x, double y,
             TMouseEvent::Button b = TMouseEvent::LeftButton) {
    viewport.press(at(x, y, b, b));
  }
  void drag(double x, double y,
            TMouseEvent::Button b = TMouseEvent::LeftButton) {
    viewport.move(at(x, y, TMouseEvent::NoButton, b));
  }
  void release(double x, double y,
               TMouseEvent::Button b = TMouseEvent::LeftButton) {
    viewport.release(at(x, y, b));
  }
  void drawLine() {
    viewport.enter();
    viewport.move(at(200, 200));
    press(200, 200);
    for (int i = 1; i <= 20; ++i) drag(200 + 10 * i, 200 + 4 * i);
    release(400, 280);
  }
};

}  // namespace shell_test

#endif
