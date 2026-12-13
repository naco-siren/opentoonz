#pragma once

#ifndef TXSHEETCMDCONTEXT_H
#define TXSHEETCMDCONTEXT_H

#include <functional>
#include <set>
#include <string>

class TXsheetHandleCore;
class TSceneHandleCore;
class TObjectHandleCore;
class TFxHandleCore;
class TColumnHandleCore;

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

  //! Asked before a command on cells deletes the columns it leaves empty:
  //! false stops the command. The interface's looks for expressions that
  //! refer to them and asks the user. Without it the command goes on.
  std::function<bool(const std::set<int> &columns)> canDeleteColumns;

  //! Called when cells were cut, or a paste was undone, before the sheet's
  //! listeners are told: the interface drops its selection of cells.
  std::function<void()> dropCellSelection;

  //! Called when columns changed places by undoing or redoing, before the
  //! sheet's listeners are told: the interface drops its selection, whatever
  //! is selected.
  std::function<void()> dropSelection;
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
