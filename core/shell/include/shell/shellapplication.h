#pragma once

#ifndef SHELLAPPLICATION_H
#define SHELLAPPLICATION_H

// The application of a native shell: the current scene, frame, column, level,
// tool..., and who follows when one of them changes (section 7 of
// doc/nexttoonz_native_shell_tools.md). The rules are those of the Qt
// application's TApp (toonz/sources/toonz/tapp.cpp), without what belongs to
// panels this shell does not have. The two are to become one once the native
// application has caught up.

#include "shell/shellcellselection.h"
#include "shell/shellcolumnselection.h"

#include "tools/toolhandlecore.h"

#include "toonz/palettecontrollercore.h"
#include "toonz/tapplication.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/tonionskinmaskhandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tselectionhandlecore.h"
#include "toonz/txsheetcmdcontext.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevelhandlecore.h"

#include "timage.h"

#include <functional>
#include <memory>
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

class DVAPI ShellApplication final : public TApplication {
public:
  //! There is one, for as long as the program: the tools keep it.
  ShellApplication();
  ~ShellApplication();
  ShellApplication(const ShellApplication &)            = delete;
  ShellApplication &operator=(const ShellApplication &) = delete;

  TFrameHandleCore *getCurrentFrame() const override { return &m_frame; }
  TXshLevelHandleCore *getCurrentLevel() const override { return &m_level; }
  TXsheetHandleCore *getCurrentXsheet() const override { return &m_xsheet; }
  TObjectHandleCore *getCurrentObject() const override { return &m_object; }
  TColumnHandleCore *getCurrentColumn() const override { return &m_column; }
  TSceneHandleCore *getCurrentScene() const override { return &m_scene; }
  ToolHandleCore *getCurrentTool() const override { return &m_tool; }
  TSelectionHandleCore *getCurrentSelection() const override;
  TOnionSkinMaskHandleCore *getCurrentOnionSkin() const override {
    return &m_onionSkin;
  }
  TPaletteHandleCore *getCurrentPalette() const override;
  TFxHandleCore *getCurrentFx() const override { return &m_fx; }
  PaletteControllerCore *getPaletteController() const override {
    return &m_palettes;
  }
  TColorStyle *getCurrentLevelStyle() const override;
  int getCurrentLevelStyleIndex() const override;
  void setCurrentLevelStyleIndex(int index, bool forceUpdate = false) override;

  //! The kind of drawing that is current: what the tools are chosen by.
  TImage::Type currentImageType() const;

  //! What the commands on the xsheet work on, and the selection they move.
  //! The history keeps copies of it, so it is here and not a panel's.
  const TXsheetCmdContext &getXsheetCmdContext() const { return m_cmdContext; }
  ShellCellSelection *getCellSelection() const { return &m_cells; }
  ShellColumnSelection *getColumnSelection() const { return &m_columns; }

  //! And its object with it.
  void setCurrentColumn(int column);

  //! Who is asked whether to go on. Without it the answer is no.
  void setAsker(std::function<bool(const std::wstring &question)> asker) {
    m_asker = std::move(asker);
  }
  //! Asks, if expressions name what is deleted with these columns.
  bool canDeleteColumns(const std::set<int> &columns, bool onlyColumns) const;
  //! Asks, if expressions name one of the columns \p renumbered, or what is
  //! deleted with \p deleted: a column is named by its number, and the
  //! expressions do not follow.
  bool canRenumberColumns(const std::set<int> &renumbered,
                          const std::set<int> &deleted = {}) const;

  //! The pointer is changing cells, or the layers' order, or the range that is
  //! played: nothing is undone meanwhile.
  bool areCellsDragged() const { return m_areCellsDragged; }
  void setCellsDragged(bool on) { m_areCellsDragged = on; }

  //! Lets the scene that was switched away from go. Not from within a
  //! notification: some of what it tells may still be on its way.
  void disposeOfOldScene() { m_scene.disposeOfOld(); }

private:
  class SceneHandle final : public TSceneHandleCore {
    std::unique_ptr<ToonzScene> m_old;
    void disposeScene(ToonzScene *scene) override { m_old.reset(scene); }

  public:
    void disposeOfOld() { m_old.reset(); }
  };

  mutable TFrameHandleCore m_frame;
  mutable TXshLevelHandleCore m_level;
  mutable TXsheetHandleCore m_xsheet;
  mutable TObjectHandleCore m_object;
  mutable TColumnHandleCore m_column;
  mutable SceneHandle m_scene;
  mutable ToolHandleCore m_tool;
  mutable TOnionSkinMaskHandleCore m_onionSkin;
  mutable TFxHandleCore m_fx;
  mutable PaletteControllerCore m_palettes;
  mutable ShellCellSelection m_cells;
  mutable ShellColumnSelection m_columns;
  std::function<bool(const std::wstring &)> m_asker;
  bool askAboutExpressions(const std::vector<std::wstring> &lost,
                           const std::vector<std::wstring> &shifted) const;
  TXsheetCmdContext m_cmdContext;
  bool m_updatingLevel = false, m_areCellsDragged = false;

  void makeCmdContext();
  void updateLevel();
  void updateFrameRange();
  void imageChanged();

  void onSceneSwitched();
  void onXsheetSwitched();
  void onXsheetChanged();
  void onColumnSwitched();
  void onLevelSwitched();
  void onLevelChanged();
  void onObjectSwitched();
  void onSplineChanged();
  void onStyleSwitched();
  void onStyleChanged();
};

#endif
