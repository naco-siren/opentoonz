#pragma once

#ifndef SHELLTIMELINE_H
#define SHELLTIMELINE_H

// The current xsheet for a shell to show and to work on (section 9.8 of
// doc/nexttoonz_native_shell_tools.md): its columns, what is in their cells,
// the cells that are selected and the commands on them. Rows and columns, no
// pixels: whether the time goes to the right or down is the view's, but for
// setHorizontal(). The rules are those of the Qt application's xsheet
// (toonz/sources/toonz/xshcellviewer.cpp, xsheetdragtool.cpp, xshcellmover.cpp,
// cellselection.cpp, cellselectioncommand.cpp, xshcolumnviewer.cpp); what the
// commands do to the cells is the core's, the same for both.
//
// Everything on the main thread.

#include "shell/shellapplication.h"

#include "toonz/txshcell.h"

#include <functional>
#include <memory>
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

class TCellExtendDrag;
class TCellMoveDrag;

struct DVAPI ShellTimelineLayer {
  enum class Kind { Empty, Drawings, Subsheet, Mesh, Sound, Text, Palette, Fx };
  Kind kind = Kind::Empty;
  std::wstring name;
  bool isVisible = true;  //!< In the viewer; the sound of a sound column.
  bool isLocked  = false;

  //! What is in it can only be looked at: the shell has no tools for it yet.
  bool isForeign() const {
    return kind != Kind::Empty && kind != Kind::Drawings;
  }
};

//! Rows of a column that show the same: a drawing that is held; of a sound or
//! an effect, all of it.
struct DVAPI ShellTimelineSpan {
  int from = 0, to = 0;    //!< Within what was asked for.
  TXshCell cell;           //!< The first one.
  bool isBegun   = false;  //!< It has rows before that,
  bool isGoingOn = false;  //!< and after.
  //! The rows before show another level, or nothing.
  bool isFirstOfLevel = false;
};

//! Held down while the pointer goes down on the cells.
struct ShellTimelineKeys {
  bool shift   = false;  //!< Cell: from what is selected on. Block: inserts.
  bool command = false;  //!< End: does not push what comes after it.
  bool option  = false;  //!< Block: overwrites; with command, copies.
};

class DVAPI ShellTimeline {
public:
  enum class Change {
    Cells,     //!< They are others, or the columns are, or how these are.
    Current,   //!< The row or the column.
    Selection  //!< Which cells are selected.
  };

  //! \p changed is told whoever changed it: a tool, the undo.
  ShellTimeline(ShellApplication &app, std::function<void(Change)> changed);
  ~ShellTimeline();
  ShellTimeline(const ShellTimeline &)            = delete;
  ShellTimeline &operator=(const ShellTimeline &) = delete;

  //! The columns are rows of the view, the first one at the bottom: what is
  //! pasted goes to the selected column and the ones below it, and what is
  //! moved stays within the columns there are, and one more.
  void setHorizontal(bool isHorizontal);
  bool isHorizontal() const { return m_isHorizontal; }

  int rowCount() const;
  int columnCount() const;
  int currentRow() const;
  int currentColumn() const;

  ShellTimelineLayer layer(int column) const;
  //! What the rows from..to show, the empty ones left out.
  std::vector<ShellTimelineSpan> spans(int column, int from, int to) const;
  //! Those of these rows where the column's movement has a keyframe.
  std::vector<int> keyframes(int column, int from, int to) const;

  //! Not before the first one; past the last one as well.
  void setCurrentRow(int row);
  void setCurrentColumn(int column);

  // Not in the history. False: there is nothing to be switched.

  bool setVisible(int column, bool isVisible);
  bool setLocked(int column, bool isLocked);

  //! None, unless cells are what is selected.
  ShellCells selection() const;

  // The pointer, on the cells. One press at a time: another one, a command, or
  // something else that is selected ends the one before.

  enum class Grip {
    Cell,   //!< selects, from there to where it is dragged
    Block,  //!< moves the selected cells, or the level that is there; as
            //!< Cell if that is empty
    End,    //!< makes the selected cells longer or shorter,
    Start   //!< or, from their first row, longer upwards
  };
  typedef ShellTimelineKeys Keys;
  //! False: there is nothing to take hold of.
  bool press(Grip grip, int row, int column, const Keys &keys = Keys());
  void drag(int row, int column);
  void release();
  bool isDragging() const { return m_press != Press::None; }
  //! Of a block that is being moved: where it is to go, and whether it can;
  //! false: none is.
  bool aim(ShellCells &cells, bool &isThere) const;

  // The commands on the cells that are selected. If one did nothing and the
  // user should know why, that is in its result.

  TCmdResult copy();
  TCmdResult cut();
  //! In front of the selected ones, or as the preferences say.
  TCmdResult paste();
  TCmdResult remove();
  TCmdResult insertEmpty();
  //! Each drawing again, in the cell after it.
  TCmdResult duplicate();
  //! A new empty drawing in each cell.
  TCmdResult addBlank();
  //! Each drawing held so many frames, whatever it was.
  TCmdResult hold(int frames);
  //! Each drawing one frame longer, or shorter.
  TCmdResult holdLonger();
  TCmdResult holdShorter();

  //! The scene they are of is let go of.
  static void forgetCopiedCells();

private:
  enum class Press { None, Select, Move, Extend };

  ShellApplication &m_app;
  std::function<void(Change)> m_changed;
  int m_xsheetListener, m_sceneListener, m_levelListener, m_columnListener,
      m_frameListener, m_selectionListener;
  bool m_isHorizontal = false;

  Press m_press  = Press::None;
  int m_pressRow = 0, m_pressColumn = 0;
  bool m_isBlockOpen = false;  // of the undo
  bool m_isGoing     = false;  // elsewhere, by itself
  std::unique_ptr<TCellMoveDrag> m_move;
  std::unique_ptr<TCellExtendDrag> m_extend;

  TXsheet *xsheet() const;
  bool isForeign(int c0, int c1) const;
  TCmdResult begin(const ShellCells &cells);
  void goAndSelect(int row, int column, ShellCells cells);
  void pressCell(int row, int column, const Keys &keys);
  bool pressBlock(int row, int column, const Keys &keys);
  bool pressEnd(bool isStart, const Keys &keys);
  template <class Command>
  TCmdResult onEachCell(const Command &command, bool returnsAlways);
  void tell(Change change);
};

#endif
