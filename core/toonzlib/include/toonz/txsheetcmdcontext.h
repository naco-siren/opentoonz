#pragma once

#ifndef TXSHEETCMDCONTEXT_H
#define TXSHEETCMDCONTEXT_H

#include "toonz/tstageobjectid.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>

class TXsheetHandleCore;
class TSceneHandleCore;
class TObjectHandleCore;
class TFxHandleCore;
class TColumnHandleCore;
class TFrameHandleCore;
class TXshLevelHandleCore;
class TPaletteHandleCore;
class TXshLevel;
class TXshSimpleLevel;
class TXsheet;
class TFrameId;
class TFx;

//! What the commands that edit the xsheet (toonz/tcellcmd.h,
//! toonz/tcolumncmd.h, toonz/tlevelcmd.h; step 21 of
//! doc/nexttoonz_core_noqt.md) work on, and what they ask the interface.
//! Their undo objects keep a copy: undoing and redoing work on the sheet
//! that is current at that moment, as everywhere in the history. So the
//! handles must live as long as the history does.
struct TXsheetCmdContext {
  TXsheetHandleCore *xsheet = nullptr;
  TSceneHandleCore *scene   = nullptr;
  TObjectHandleCore *object = nullptr;
  TFxHandleCore *fx         = nullptr;
  TColumnHandleCore *column = nullptr;
  TFrameHandleCore *frame   = nullptr;
  TXshLevelHandleCore *level = nullptr;
  //! The current level's palette (PaletteControllerCore).
  TPaletteHandleCore *levelPalette = nullptr;

  //! Asked before a command on cells deletes the columns it leaves empty:
  //! false stops the command. The interface's looks for expressions that
  //! refer to them and asks the user. Without it the command goes on.
  std::function<bool(const std::set<int> &columns)> canDeleteColumns;

  //! Called when cells were cut, or a paste was undone, before the sheet's
  //! listeners are told: the interface drops its selection of cells.
  std::function<void()> dropCellSelection;

  //! Called when undoing or redoing a drag of the smart tab, or of columns,
  //! has nobody to select them (selectCells(), selectColumns()), before the
  //! sheet's listeners are told: the interface drops its selection, whatever
  //! is selected.
  std::function<void()> dropSelection;

  //! Called when undoing or redoing a drag of the smart tab or of cells,
  //! before the sheet's listeners are told: the interface selects these
  //! cells, as they were selected before the drag (undoing) or after it
  //! (redoing). Without it the smart tab drops the selection, the cells leave
  //! it as it is.
  std::function<void(int r0, int c0, int r1, int c1)> selectCells;

  //! Called when cells were pasted over others, and by undoing and redoing
  //! that, before the sheet's listeners are told: the interface selects these
  //! cells if cells are selected, and leaves any other selection as it is.
  std::function<void(int r0, int c0, int r1, int c1)> moveCellSelection;

  //! Called when undoing or redoing a drag of keyframes, before the sheet's
  //! listeners are told: the interface selects these (row, column), as they
  //! were before the drag (undoing) or after it (redoing), if keyframes are
  //! selected, and leaves any other selection as it is.
  std::function<void(const std::set<std::pair<int, int>> &positions)>
      moveKeyframeSelection;

  //! Called when undoing or redoing moved columns, before the sheet's
  //! listeners are told: the interface selects them where they are now, as
  //! they were selected before the move (undoing) or after it (redoing).
  //! Without it the selection is dropped, whatever is selected.
  std::function<void(const std::set<int> &columns)> selectColumns;

  //! Called when undoing or redoing put columns of a sub-xsheet in its place
  //! or the other way round, before the sheet's listeners are told: the
  //! interface selects these if columns are selected, and leaves any other
  //! selection as it is.
  std::function<void(const std::set<int> &columns)> moveColumnSelection;

  //! Called when columns, pegbars and fxs were moved or copied from one sheet
  //! to another, with where they are now: the interface's register of the
  //! expressions follows them, and changes the ones that name them, if the
  //! preference says so. \p isNew: the sheet they went to was empty.
  std::function<void(TXsheet *from, TXsheet *to, bool isNew,
                     const std::map<TStageObjectId, TStageObjectId> &objects,
                     const std::map<TFx *, TFx *> &fxs)>
      contentsMoved;

  //! Called when a sub-xsheet was left: the picture the interface may keep to
  //! show it small is not right any more.
  std::function<void(TXshLevel *level)> subsheetClosed;

  //! Called when undoing or redoing created or took away a drawing, which
  //! may be the one on the screen.
  std::function<void(TXshSimpleLevel *level, const TFrameId &fid)>
      drawingChanged;

  //! Called when the current cell shows another image: the tool looks at it.
  std::function<void()> currentImageChanged;

  //! Called when the pictures the interface may keep of these frames, to
  //! show them small, are not right any more, or are not needed.
  std::function<void(TXshSimpleLevel *level, const std::set<TFrameId> &frames,
                     bool removed)>
      iconsChanged;
};

//! Whether a command did something; if it did not and the user should know
//! why, the text, in the interface's language (uiText() of
//! ttranslatabletext.h).
struct TCmdResult {
  bool done = false;
  std::wstring error;

  static TCmdResult ok() {
    TCmdResult r;
    r.done = true;
    return r;
  }
  static TCmdResult nothing() { return TCmdResult(); }
  static TCmdResult failed(const std::wstring &why) {
    TCmdResult r;
    r.error = why;
    return r;
  }

  explicit operator bool() const { return done; }
};

#endif
