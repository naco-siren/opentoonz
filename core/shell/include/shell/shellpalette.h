#pragma once

#ifndef SHELLPALETTE_H
#define SHELLPALETTE_H

// The palette of the current level for a shell to show (section 9.2 of
// doc/nexttoonz_native_shell_tools.md): its pages, the styles of one of them,
// which one is drawn with, and its colour, to be looked at and changed. The
// rules are those of the Qt application's palette viewer and style editor
// (toonz/sources/toonzqt/paletteviewergui.cpp, styleeditor.cpp). Of a style
// that is more than a colour, a texture or a brush, only the colour can be
// changed, if it has one.

#include "shell/shellapplication.h"

#include "toonz/viewer/colorwheel.h"

#include "tcolorstyles.h"
#include "tpalette.h"

#include <functional>
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

struct DVAPI ShellPaletteStyle {
  int id = -1;
  std::wstring name;
  TPixel32 color;           //!< Its main one.
  bool isPlain     = true;  //!< Only a colour: there is no need of its icon.
  bool isAutopaint = false;
};

class DVAPI ShellPalette {
public:
  enum class Change {
    Styles,  //!< They are others, or the pages are.
    Values   //!< What they look like, which is current, or its colour.
  };
  enum Channel { Red, Green, Blue, Matte, Hue, Saturation, Value };

  //! \p changed is told whoever changed it: a tool, the undo.
  ShellPalette(ShellApplication &app, std::function<void(Change)> changed);
  ~ShellPalette();
  ShellPalette(const ShellPalette &)            = delete;
  ShellPalette &operator=(const ShellPalette &) = delete;

  //! The level has none, or there is no level: nothing can be done.
  bool isEmpty() const { return !palette(); }
  //! Styles can be chosen, and nothing changed.
  bool isLocked() const;

  const std::vector<std::wstring> &pages() const { return m_pages; }
  int page() const { return m_page; }
  //! The styles of that page.
  const std::vector<ShellPaletteStyle> &styles() const { return m_styles; }
  //! The one that is drawn with; it may be on another page, or be none.
  int current() const;
  //! A picture of it, until it changes; null: there is no such style.
  TRaster32P icon(int style, const TDimension &size) const;

  // Each says whether it was done.

  bool showPage(int page);
  //! The page it is on is shown.
  bool select(int style);
  //! On the page shown, with the current colour; it is the current one then.
  bool addStyle();
  bool addPage();
  bool renameStyle(int style, const std::wstring &name);
  bool renamePage(int page, const std::wstring &name);

  // The colour of the current style.

  //! False: it has none, or is not to be changed.
  bool hasColor() const;
  TPixel32 color() const { return m_color; }
  //! As it was chosen: a grey keeps the hue it was given.
  ColorWheel::Color wheelColor() const { return m_wheelColor; }
  static int most(Channel channel);
  int channel(Channel channel) const;

  // While it is dragged the picture follows, and there is one undo, when it
  // is let go of: the last call is one without isDragging.

  bool setChannel(Channel channel, int value, bool isDragging = false);
  bool setWheelColor(const ColorWheel::Color &color, bool isDragging = false);
  bool setColor(const TPixel32 &color, bool isDragging = false);

private:
  ShellApplication &m_app;
  std::function<void(Change)> m_changed;
  int m_paletteListener, m_frameListener;

  TPaletteP m_shown;  // whose these are
  std::vector<std::wstring> m_pages;
  std::vector<ShellPaletteStyle> m_styles;
  int m_page = 0, m_shownCurrent = -1;
  TPixel32 m_color;
  ColorWheel::Color m_wheelColor;

  // What is being dragged was that before
  TPaletteP m_draggedPalette;
  int m_draggedStyle = -1;
  TColorStyleP m_before;

  TPaletteHandleCore *handle() const;
  TPalette *palette() const;
  bool mayChange() const;
  bool apply(const TPixel32 &color, const ColorWheel::Color &wheel,
             bool isDragging);
  void letGo();
  void showCurrentPage();
  void followFrame();
  void update();
};

#endif
