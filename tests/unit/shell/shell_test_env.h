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
};

class ViewportHost final : public ShellViewport::Host {
public:
  int redraws = 0, cursor = -1;
  std::vector<std::wstring> disabled;
  void redraw() override { ++redraws; }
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
    asked        = DocumentHost();
    window       = ViewportHost();
    asked.answer = DocumentHost::Answer::DontSave;
    viewport.resize(TDimension(Lx, Ly), 1);
    app.getCurrentTool()->setTool(T_Hand);
    // what is drawn on an empty cell, unless a test wants another
    Preferences::instance()->setValue(DefLevelType, PLI_XSHLEVEL);
    ASSERT_TRUE(document.newScene());
    asked = DocumentHost();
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
