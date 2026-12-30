// Each function follows the one of TApp (toonz/sources/toonz/tapp.cpp) named
// before it.

#include "shell/shellapplication.h"

#include "tools/tool.h"
#include "tools/toolcommandids.h"
#include "tools/toolutils.h"

#include "toonz/fullcolorpalette.h"
#include "toonz/preferences.h"
#include "toonz/preferencesitemids.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshlevelcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshpalettelevel.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"
#include "toutputproperties.h"

#include "tpalette.h"
#include "ttranslatabletext.h"

#include <algorithm>
#include <vector>

//-----------------------------------------------------------------------------

ShellApplication::ShellApplication() {
  // A drawing on pixels is as large as the camera: what is drawn anywhere in
  // the picture is on it. Not for the file, which the Qt application reads too.
  Preferences::instance()->setValue(newLevelSizeToCameraSizeEnabled, true,
                                    false);

  // in the order of TApp's connections, which is the order of being told
  m_xsheet.addListener([this](TXsheetHandleCore::Event e, int) {
    switch (e) {
    case TXsheetHandleCore::Event::XsheetChanged:
      onXsheetChanged();
      break;
    case TXsheetHandleCore::Event::XsheetSwitched:
      onXsheetSwitched();
      break;
    case TXsheetHandleCore::Event::XsheetSoundChanged:
      m_xsheet.getXsheet()->invalidateSound();
      break;
    default:
      break;
    }
  });
  m_scene.addListener([this](const TSceneHandleCore::Notification &n) {
    switch (n.event) {
    case TSceneHandleCore::Event::SceneSwitched:
      onSceneSwitched();
      break;
    case TSceneHandleCore::Event::SceneChanged:
      updateFrameRange();
      m_tool.updateMatrix();
      break;
    case TSceneHandleCore::Event::PreferenceChanged:
      if (n.name == "DefLevelType" || n.name == "EnableAutocreation")
        updateLevel();
      break;
    default:
      break;
    }
  });
  m_frame.addListener([this](TFrameHandleCore::Event e) {
    if (e != TFrameHandleCore::Event::FrameSwitched) return;
    updateLevel();
    imageChanged();
  });
  m_column.addListener([this](TColumnHandleCore::Event) {
    onColumnSwitched();
    imageChanged();
  });
  m_level.addListener([this](TXshLevelHandleCore::Event e, TXshLevel *) {
    if (e == TXshLevelHandleCore::Event::XshLevelSwitched) {
      imageChanged();
      onLevelSwitched();
    } else if (e == TXshLevelHandleCore::Event::XshLevelChanged)
      onLevelChanged();
  });
  m_object.addListener([this](TObjectHandleCore::Event e, bool) {
    if (e == TObjectHandleCore::Event::ObjectSwitched)
      onObjectSwitched();
    else if (e == TObjectHandleCore::Event::SplineChanged)
      onSplineChanged();
  });
  m_palettes.getCurrentLevelPalette()->addListener(
      [this](TPaletteHandleCore::Event e, bool) {
        switch (e) {
        case TPaletteHandleCore::Event::PaletteChanged:
          m_scene.setDirtyFlag(true);
          break;
        case TPaletteHandleCore::Event::ColorStyleSwitched:
          onStyleSwitched();
          break;
        case TPaletteHandleCore::Event::ColorStyleChangedOnMouseRelease:
          onStyleChanged();
          break;
        default:
          break;
        }
      });
  m_palettes.getCurrentCleanupPalette()->addListener(
      [this](TPaletteHandleCore::Event e, bool) {
        if (e == TPaletteHandleCore::Event::PaletteChanged)
          m_scene.notifySceneChanged();
      });

  TTool::updateToolsPropertiesTranslation();
  TTool::setApplication(this);
  makeCmdContext();
}

//-----------------------------------------------------------------------------

// TApp::TApp(). Of what that has there are no expressions' register, no small
// pictures and no selection of keyframes here.
void ShellApplication::makeCmdContext() {
  m_cmdContext                   = TTool::getCmdContext();
  m_cmdContext.dropCellSelection = [this] {
    if (m_cells.isCurrent()) m_cells.selectNone();
  };
  m_cmdContext.dropSelection = [] {
    if (TSelection *selection = TSelection::getCurrent())
      selection->selectNone();
  };
  m_cmdContext.selectCells = [this](int r0, int c0, int r1, int c1) {
    if (m_cells.isCurrent())
      m_cells.select(r0, c0, r1, c1);
    else
      m_cmdContext.dropSelection();
  };
  m_cmdContext.moveCellSelection = [this](int r0, int c0, int r1, int c1) {
    if (m_cells.isCurrent()) m_cells.select(r0, c0, r1, c1);
  };
  m_cmdContext.selectColumns = [this](const std::set<int> &columns) {
    if (m_columns.isCurrent())
      m_columns.select(columns);
    else
      m_cmdContext.dropSelection();
  };
  m_cmdContext.moveColumnSelection = [this](const std::set<int> &columns) {
    if (m_columns.isCurrent()) m_columns.select(columns);
  };
  m_cmdContext.canDeleteColumns = [this](const std::set<int> &columns) {
    return canDeleteColumns(columns, true);
  };
  m_cmdContext.drawingChanged      = ToolUtils::notifyDrawingChanged;
  m_cmdContext.currentImageChanged = [this] { imageChanged(); };
}

//-----------------------------------------------------------------------------

// ExpressionReferenceManager::doCheckReferenceDeletion(); but that one is only
// asked if the preference says that expressions follow what they name, which
// they do not here
bool ShellApplication::canDeleteColumns(const std::set<int> &columns,
                                        bool onlyColumns) const {
  return askAboutExpressions(TColumnCmd::expressionsThatName(
                                 columns, m_xsheet.getXsheet(), onlyColumns),
                             {});
}

bool ShellApplication::canRenumberColumns(const std::set<int> &renumbered,
                                          const std::set<int> &deleted) const {
  TXsheet *xsh = m_xsheet.getXsheet();
  return askAboutExpressions(
      TColumnCmd::expressionsThatName(deleted, xsh),
      TColumnCmd::expressionsThatShift(renumbered, deleted, xsh));
}

bool ShellApplication::askAboutExpressions(
    const std::vector<std::wstring> &lost,
    const std::vector<std::wstring> &shifted) const {
  if (lost.empty() && shifted.empty()) return true;
  std::wstring question;
  const auto list = [&](const std::wstring &title,
                        const std::vector<std::wstring> &names) {
    if (names.empty()) return;
    question += title;
    for (const std::wstring &name : names) question += L"\n  " + name;
    question += L"\n";
  };
  list(uiText("ExpressionReferenceManager",
              QT_TRANSLATE_NOOP(
                  "ExpressionReferenceManager",
                  "Following parameters will lose reference in expressions:")),
       lost);
  list(uiText("ShellApplication",
              QT_TRANSLATE_NOOP(
                  "ShellApplication",
                  "Expressions name columns by their numbers, which will "
                  "change. When the scene is opened again, the expressions of "
                  "the following parameters will refer to other columns:")),
       shifted);
  question += uiText(
      "ExpressionReferenceManager",
      QT_TRANSLATE_NOOP("ExpressionReferenceManager",
                        "Do you want to continue the operation anyway ?"));
  return m_asker && m_asker(question);
}

//-----------------------------------------------------------------------------

// XsheetViewer::setCurrentColumn(), without the fxs' settings
void ShellApplication::setCurrentColumn(int column) {
  column = std::max(0, column);
  if (column == m_column.getColumnIndex() && m_column.getColumn()) return;
  m_column.setColumnIndex(column);
  if (m_object.isSpline()) m_object.setIsSpline(false);
  m_object.setObjectId(TStageObjectId::ColumnId(column));
}

//-----------------------------------------------------------------------------

ShellApplication::~ShellApplication() {
  m_columns.makeNotCurrent();
  m_cells.makeNotCurrent();
  if (TTool::getApplication() == this) TTool::setApplication(nullptr);
}

//-----------------------------------------------------------------------------

TSelectionHandleCore *ShellApplication::getCurrentSelection() const {
  return TSelectionHandleCore::getCurrent();
}

TPaletteHandleCore *ShellApplication::getCurrentPalette() const {
  return m_palettes.getCurrentPalette();
}

TColorStyle *ShellApplication::getCurrentLevelStyle() const {
  return m_palettes.getCurrentLevelPalette()->getStyle();
}

int ShellApplication::getCurrentLevelStyleIndex() const {
  return m_palettes.getCurrentLevelPalette()->getStyleIndex();
}

void ShellApplication::setCurrentLevelStyleIndex(int index, bool forceUpdate) {
  m_palettes.getCurrentLevelPalette()->setStyleIndex(index, forceUpdate);
}

//-----------------------------------------------------------------------------

// TApp::getCurrentImageType()
TImage::Type ShellApplication::currentImageType() const {
  TXshSimpleLevel *sl = nullptr;
  if (m_frame.isEditingScene()) {
    const int row = m_frame.getFrame(), col = m_column.getColumnIndex();
    if (col < 0) {
      const int type = Preferences::instance()->getDefLevelType();
      return type == PLI_XSHLEVEL   ? TImage::VECTOR
             : type == TZP_XSHLEVEL ? TImage::TOONZ_RASTER
                                    : TImage::RASTER;
    }
    TXsheet *xsh = m_xsheet.getXsheet();
    if (!xsh) return TImage::NONE;
    if (xsh->getColumn(col) && xsh->getColumn(col)->getSoundColumn())
      return TImage::VECTOR;
    TXshCell cell = xsh->getCell(row, col);
    if (cell.isEmpty()) {
      int r0, r1;
      xsh->getCellRange(col, r0, r1);
      if (r0 < 0 || r0 > r1) return TImage::NONE;  // the column is empty
      cell = xsh->getCell(r0, col);
    }
    sl = cell.getSimpleLevel();
  } else if (m_frame.isEditingLevel())
    sl = m_level.getSimpleLevel();

  switch (sl ? sl->getType() : UNKNOWN_XSHLEVEL) {
  case TZP_XSHLEVEL:
    return TImage::TOONZ_RASTER;
  case OVL_XSHLEVEL:
    return TImage::RASTER;
  case META_XSHLEVEL:
    return TImage::META;
  case MESH_XSHLEVEL:
    return TImage::MESH;
  case PLI_XSHLEVEL:
    return TImage::VECTOR;
  default:
    return TImage::NONE;
  }
}

//-----------------------------------------------------------------------------

// TApp::onImageChanged(), without the assistants' tool, which is not chosen
// here
void ShellApplication::imageChanged() {
  m_tool.onImageChanged(currentImageType());
}

//-----------------------------------------------------------------------------

// TApp::updateXshLevel()
void ShellApplication::updateLevel() {
  if (!m_frame.isEditingScene()) return;
  TXsheet *xsh = m_xsheet.getXsheet();
  if (!xsh) return;
  const int frame = m_frame.getFrame(), column = m_column.getColumnIndex();
  TXshColumn *xshColumn = column >= 0 ? xsh->getColumn(column) : nullptr;

  TXshLevel *xl = nullptr;
  if (xshColumn && xshColumn->getSoundColumn()) {
    TXshSoundColumn *sound = xshColumn->getSoundColumn();
    if (sound->m_levels.size() > 0) xl = sound->m_levels.at(0)->getSoundLevel();
  } else if (column >= 0 && frame >= 0 && !xsh->isColumnEmpty(column)) {
    xl = xsh->getCell(frame, column).m_level.getPointer();
    // an empty cell: the level of the one before
    if (!xl && frame > 0)
      xl = xsh->getCell(frame - 1, column).m_level.getPointer();
  }

  TPaletteHandleCore *levelPalette = m_palettes.getCurrentLevelPalette();
  TPalette *currentPalette = m_palettes.getCurrentPalette()->getPalette();
  const bool editingCleanup =
      currentPalette && currentPalette->isCleanupPalette();
  // the palette is set below: onLevelSwitched() is not to clear it first
  m_updatingLevel = true;
  m_level.setLevel(xl);
  m_updatingLevel = false;

  // the level can be the same and its palette another
  const int styleIndex = levelPalette->getStyleIndex();
  if (xl && xl->getSimpleLevel()) {
    levelPalette->setPalette(xl->getSimpleLevel()->getPalette(), styleIndex);
    if (xl->getType() == OVL_XSHLEVEL && editingCleanup)
      m_palettes.editCleanupPalette();
  } else if (xl && xl->getPaletteLevel()) {
    levelPalette->setPalette(xl->getPaletteLevel()->getPalette(), styleIndex);
  } else {
    // where a drawing would be made, the palette it would have
    TPalette *rasterPalette  = nullptr;
    Preferences *preferences = Preferences::instance();
    if (!xl && column >= 0 && frame >= 0 &&
        preferences->isAutoCreateEnabled() &&
        (!xshColumn || (xshColumn->getLevelColumn() && !xshColumn->isLocked() &&
                        xshColumn->isCamstandVisible()))) {
      if (xsh->isColumnEmpty(column)) {
        if (preferences->getDefLevelType() == OVL_XSHLEVEL)
          rasterPalette =
              FullColorPalette::instance()->getPalette(m_scene.getScene());
      } else {
        int r0, r1;
        xsh->getCellRange(column, r0, r1);
        int previous = std::min(frame - 1, r1);
        int next     = std::max(frame + 1, r0);
        while (previous >= r0 && xsh->getCell(previous, column).isEmpty())
          --previous;
        while (next <= r1 && xsh->getCell(next, column).isEmpty()) ++next;
        TXshSimpleLevel *near =
            previous >= r0 ? xsh->getCell(previous, column).getSimpleLevel()
            : next <= r1   ? xsh->getCell(next, column).getSimpleLevel()
                           : nullptr;
        if (near && near->getType() == OVL_XSHLEVEL && !near->isSubsequence() &&
            !near->isReadOnly())
          rasterPalette = near->getPalette();
      }
    }
    levelPalette->setPalette(rasterPalette);
    if (rasterPalette && editingCleanup) m_palettes.editCleanupPalette();
  }
}

//-----------------------------------------------------------------------------

// TApp::updateCurrentFrame()
void ShellApplication::updateFrameRange() {
  ToonzScene *scene = m_scene.getScene();
  if (!scene) return;
  m_frame.setSceneFrameSize(scene->getFrameCount());
  int f0, f1, step;
  scene->getProperties()->getPreviewProperties()->getRange(f0, f1, step);
  if (f0 > f1) {
    f0 = 0;
    f1 = scene->getFrameCount() - 1;
  }
  if (f0 == m_frame.getStartFrame() && f1 == m_frame.getEndFrame()) return;
  m_frame.setFrameRange(f0, f1);
  if (TXshSimpleLevel *sl = m_level.getSimpleLevel()) {
    std::vector<TFrameId> fids;
    sl->getFids(fids);
    m_frame.setFrameIds(fids);
  }
}

//-----------------------------------------------------------------------------

void ShellApplication::onSceneSwitched() {
  m_xsheet.setXsheet(m_scene.getScene()->getXsheet());
  m_frame.setFrame(0);
  m_onionSkin.clear();
  updateFrameRange();
  imageChanged();
}

void ShellApplication::onXsheetSwitched() {
  const int column = m_column.getColumnIndex();
  if (column >= 0) m_object.setObjectId(TStageObjectId::ColumnId(column));
  updateLevel();
  m_fx.setFx(nullptr);
}

void ShellApplication::onXsheetChanged() {
  updateLevel();
  updateFrameRange();
  imageChanged();
}

void ShellApplication::onColumnSwitched() {
  updateLevel();
  const int column = m_column.getColumnIndex();
  if (column >= 0)
    m_object.setObjectId(TStageObjectId::ColumnId(column));
  else if (TXsheet *xsh = m_xsheet.getXsheet())
    m_object.setObjectId(TStageObjectId::CameraId(xsh->getCameraColumnIndex()));
}

//-----------------------------------------------------------------------------

void ShellApplication::onLevelSwitched() {
  TPaletteHandleCore *levelPalette = m_palettes.getCurrentLevelPalette();
  if (TXshLevel *level = m_level.getLevel()) {
    if (TXshSimpleLevel *sl = level->getSimpleLevel()) {
      levelPalette->setPalette(sl->getPalette());
      TPalette *current = m_palettes.getCurrentPalette()->getPalette();
      if (sl->getType() == OVL_XSHLEVEL && current &&
          current->isCleanupPalette())
        m_palettes.editCleanupPalette();
      return;
    }
    if (TXshPaletteLevel *pl = level->getPaletteLevel()) {
      levelPalette->setPalette(pl->getPalette());
      return;
    }
  }
  if (!m_updatingLevel) levelPalette->setPalette(nullptr);
}

void ShellApplication::onLevelChanged() {
  std::vector<TFrameId> fids;
  if (TXshLevel *level = m_level.getLevel()) level->getFids(fids);
  m_frame.setFrameIds(fids);
  imageChanged();
}

//-----------------------------------------------------------------------------

void ShellApplication::onObjectSwitched() {
  TStageObjectSpline *spline = nullptr;
  if (m_object.isSpline())
    spline = m_xsheet.getXsheet()
                 ->getStageObject(m_object.getObjectId())
                 ->getSpline();
  m_object.setSplineObject(spline);
  imageChanged();
}

void ShellApplication::onSplineChanged() {
  if (!m_object.isSpline()) return;
  TStageObject *object =
      m_xsheet.getXsheet()->getStageObject(m_object.getObjectId());
  object->setOffset(object->getOffset());  // it is to be computed again
}

//-----------------------------------------------------------------------------

// TApp::onLevelColorStyleSwitched(); the checks and the icons, which show the
// style that is current, are not in this shell
void ShellApplication::onStyleSwitched() {
  if (!m_level.getLevel()) return;
  m_level.notifyLevelViewChange();
  m_scene.notifySceneChanged(false);
}

// TApp::onLevelColorStyleChanged()
void ShellApplication::onStyleChanged() {
  m_scene.setDirtyFlag(true);
  if (TXshSimpleLevel *sl = m_level.getSimpleLevel()) sl->onPaletteChanged();
}
