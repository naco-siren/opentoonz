#pragma once

#ifndef SHELLLAYERS_H
#define SHELLLAYERS_H

// What a shell does to the layers, the columns of the current xsheet, as a
// whole (section 9.17 of doc/nexttoonz_native_shell_tools.md): new ones,
// deleting, names, and their order. What they show, and the cells, are
// ShellTimeline's. The rules are those of the Qt application
// (toonz/sources/toonz/xshcolumnviewer.cpp, ColumnMoveDragTool of
// xsheetdragtool.cpp, columnselection.cpp, levelcreatepopup.cpp); what is done
// is the core's, the same for both.
//
// Everything on the main thread.

#include "shell/shellapplication.h"

#include <set>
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

//! Held down while the pointer goes down on a layer's name.
struct ShellLayersKeys {
  bool shift   = false;  //!< Also those between it and what is selected.
  bool command = false;  //!< Also this one.
};

class DVAPI ShellLayers {
public:
  explicit ShellLayers(ShellApplication &app) : m_app(app) {}
  ~ShellLayers() { release(); }
  ShellLayers(const ShellLayers &)            = delete;
  ShellLayers &operator=(const ShellLayers &) = delete;

  //! None, unless layers are what is selected.
  std::set<int> selection() const;

  // The pointer, on their names. It selects, and what is selected goes where
  // it is dragged, at once; in the history that is one step.

  typedef ShellLayersKeys Keys;
  //! False: a tool is busy. One without cells is selected but stays there.
  //! One of several that are selected takes them all along; if it is not
  //! dragged, it is the only one after that, or with command none of them.
  bool press(int column, const Keys &keys = Keys());
  void drag(int column);
  //! Asks if expressions name a layer that has another number now; told not
  //! to go on, puts them back.
  void release();
  bool isDragging() const { return m_first >= 0; }

  //! A level with an empty drawing at the current frame, of PLI_, TZP_ or
  //! OVL_XSHLEVEL, as the Qt application's New Level makes it if nothing is
  //! changed there: in the current column, or if there is something at that
  //! frame, in a new one above it. Then the layers above get other numbers:
  //! asks as release() does.
  TCmdResult add(int levelType);
  //! The selected ones. Asks first if that breaks an expression, also of one
  //! that stays but gets another number.
  TCmdResult remove();

  bool canRename(int column) const;
  //! As ShellTimelineLayer::name says it now. Empty: its name from the
  //! beginning again.
  TCmdResult rename(int column, const std::wstring &name);

private:
  ShellApplication &m_app;
  int m_grabbed = 0;           // the pointer's, from the lowest one that moves
  int m_first = -1, m_at = 0;  // that one's place, at the beginning and now
  int m_clicked = -1;          // one that was selected, until it is dragged
  Keys m_keys;

  TXsheet *xsheet() const;
};

#endif
