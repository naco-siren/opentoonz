#pragma once

#ifndef TOOLMENU_H
#define TOOLMENU_H

// The commands a tool puts in the viewer's context menu. The shell makes the
// menu of them (SceneViewerContextMenu in the Qt application): nothing of Qt
// here (step 6 of doc/nexttoonz_phase3_canvas.md).

// STD includes
#include <functional>
#include <string>

class TToolMenu {
public:
  virtual ~TToolMenu() {}

  //! A command of the application, by its id (menubarcommandids.h,
  //! toolcommandids.h): its text, icon and shortcut are the application's.
  virtual void addCommand(const char *commandId) = 0;

  //! A command of the tool's own. \p text is already translated.
  virtual void addAction(const std::wstring &text,
                         std::function<void()> action) = 0;

  //! The same, for something that is on or off; \p action gets what it is to
  //! become.
  virtual void addToggle(const std::wstring &text, bool on,
                         std::function<void(bool)> action) = 0;

  virtual void addSeparator() = 0;

  //! Whether Shift is held while the menu opens.
  virtual bool isShiftPressed() const = 0;
};

#endif
