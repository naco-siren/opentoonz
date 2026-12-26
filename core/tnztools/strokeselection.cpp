

#include "tools/strokeselection.h"
#include "vectorselectiontool.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tcamera.h"
#include <cmath>

// TnzTools includes
#include "tools/imagegrouping.h"
#include "tools/toolhandlecore.h"
#include "tools/toolservices.h"
#include "tools/tool.h"
#include "tools/toolutils.h"

// TnzQt includes
#include "toonz/selectioncommandids.h"
#include "toonz/fillinginformation.h"
#include "toonz/tselectionhandlecore.h"
#include "toonz/tclipboard.h"
#include "toonz/strokesdata.h"
#include "toonz/rasterimagedata.h"

// TnzLib includes
#include "toonz/tpalettehandlecore.h"
#include "toonz/palettecontrollercore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/txshlevelhandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheethandlecore.h"

#include "toonz/tcenterlinevectorizer.h"
#include "toonz/stage.h"
#include "toonz/tstageobject.h"
#include "toonz/toonzscene.h"
#include "toonz/sceneproperties.h"
#include "toonz/tframehandlecore.h"
#include "toonz/customvectorbrushexporter.h"
#include "toonz/toonzfolders.h"
#include "toonz/txshlevel.h"

// TnzCore includes
#include "tthreadmessage.h"
#include "tundo.h"
#include "tmessage.h"
#include "tstroke.h"
#include "tsystem.h"
#include "tvectorimage.h"
#include "tcolorstyles.h"
#include "tpalette.h"

#include "toonz/txshcell.h"

//=============================================================================
namespace {

void vectorizeToonzImageData(const TVectorImageP &image,
                             const ToonzImageData *tiData,
                             std::set<int> &indexes, TPalette *palette,
                             const VectorizerConfiguration &config) {
  if (!tiData) return;
  TBusyScope busy;
  TRasterP ras;
  std::vector<TRectD> rects;
  std::vector<TStroke> strokes;
  std::vector<TStroke> originalStrokes;
  TAffine affine;
  double dpiX, dpiY;
  tiData->getData(ras, dpiX, dpiY, rects, strokes, originalStrokes, affine,
                  image->getPalette());
  TRasterCM32P rasCM = ras;
  TToonzImageP ti(rasCM, rasCM->getBounds());
  VectorizerCore vc;
  TVectorImageP vi = vc.vectorize(ti, config, palette);
  assert(vi);
  vi->setPalette(palette);

  TScale sc(dpiX / Stage::inch, dpiY / Stage::inch);
  int i;
  TRectD selectionBounds;
  for (i = 0; i < (int)rects.size(); i++) selectionBounds += rects[i];
  for (i = 0; i < (int)strokes.size(); i++)
    selectionBounds += strokes[i].getBBox();
  TTranslation tr(selectionBounds.getP00());

  for (i = 0; i < (int)vi->getStrokeCount(); i++) {
    TStroke *stroke = vi->getStroke(i);
    stroke->transform(sc.inv() * affine * tr, true);
  }

  UINT oldImageSize = image->getStrokeCount();
  image->mergeImage(vi, TAffine());
  UINT newImageSize = image->getStrokeCount();
  indexes.clear();
  for (UINT sI = oldImageSize; sI < newImageSize; sI++) indexes.insert(sI);
}

//-----------------------------------------------------------------------------

void copyStrokesWithoutUndo(TVectorImageP image, std::set<int> &indexes) {
  std::unique_ptr<StrokesData> data(new StrokesData());
  data->setImage(image, indexes);
  TClipboard::instance()->setData(std::move(data));
}

//-----------------------------------------------------------------------------

// What the clipboard has to paste: this program's data, else the strokes of
// another run of it; nullptr if none.
std::unique_ptr<TClipboardData> copyOfClipboard() {
  const TClipboard *clipboard = TClipboard::instance();
  const TClipboardData *data  = clipboard->data();
  std::unique_ptr<TClipboardData> copy;
  if (!dynamic_cast<const StrokesData *>(data))
    copy = clipboard->transferredStrokes();
  if (!copy && data) copy.reset(data->clone());
  return copy;
}

//-----------------------------------------------------------------------------

bool pasteStrokesWithoutUndo(TVectorImageP image, std::set<int> &outIndexes,
                             const TClipboardData *data,
                             TSceneHandleCore *sceneHandle,
                             bool insert = true) {
  TThread::MutexLocker lock(image->getMutex());
  const StrokesData *stData    = dynamic_cast<const StrokesData *>(data);
  const ToonzImageData *tiData = dynamic_cast<const ToonzImageData *>(data);
  const FullColorImageData *fciData =
      dynamic_cast<const FullColorImageData *>(data);
  std::set<int> indexes = outIndexes;
  if (stData)
    stData->getImage(image, indexes, insert);
  else if (tiData) {
    ToonzScene *scene = sceneHandle->getScene();
    assert(scene);

    const VectorizerParameters *vParams =
        scene->getProperties()->getVectorizerParameters();
    assert(vParams);

    std::unique_ptr<VectorizerConfiguration> config(
        vParams->getCurrentConfiguration(0.0));
    vectorizeToonzImageData(image, tiData, indexes, image->getPalette(),
                            *config);
  } else if (fciData) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject",
            "The copied selection cannot be pasted in the current drawing.")));
    return false;
  } else
    return false;

  StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
      TTool::getApplication()->getCurrentSelection()->getSelection());
  if (selection) selection->notifyView();
  outIndexes = indexes;  // outIndexes is a reference  to current  selection, so
                         // the notifyImageChanged could reset it!
  return true;
}

//-----------------------------------------------------------------------------

void deleteStrokesWithoutUndo(TVectorImageP image, std::set<int> &indexes) {
  TThread::MutexLocker lock(image->getMutex());
  std::vector<int> indexesV(indexes.begin(), indexes.end());
  TRectD bbox;
  UINT i = 0;
  for (; i < indexesV.size(); i++)
    bbox += image->getStroke(indexesV[i])->getBBox();

  std::vector<TFilledRegionInf> regions;
  ImageUtils::getFillingInformationOverlappingArea(image, regions, bbox);

  TVectorImageP other = image->splitImage(indexesV, true);

  indexes.clear();

  TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
      TTool::getApplication()->getCurrentSelection()->getSelection());
  if (selection) selection->notifyView();
}

//-----------------------------------------------------------------------------

void cutStrokesWithoutUndo(TVectorImageP image, std::set<int> &indexes) {
  copyStrokesWithoutUndo(image, indexes);
  deleteStrokesWithoutUndo(image, indexes);
}

//=============================================================================
// PasteStrokesUndo
//-----------------------------------------------------------------------------

class PasteStrokesUndo final : public ToolUtils::TToolUndo {
  std::set<int> m_indexes;
  std::unique_ptr<TClipboardData> m_data;
  TSceneHandleCore *m_sceneHandle;

public:
  PasteStrokesUndo(TXshSimpleLevel *level, const TFrameId &frameId,
                   std::set<int> &indexes, std::unique_ptr<TClipboardData> data,
                   TPaletteP oldPalette, TSceneHandleCore *sceneHandle,
                   bool createdFrame, bool createdLevel)
      : TToolUndo(level, frameId, createdFrame, createdLevel, oldPalette)
      , m_indexes(indexes)
      , m_data(std::move(data))
      , m_sceneHandle(sceneHandle) {}

  void undo() const override {
    TVectorImageP image = m_level->getFrame(m_frameId, true);

    // Se la selezione corrente e' la stroke selection devo svuotarla,
    // altrimenti puo' rimanere selezionato uno stroke che non esiste piu'.
    StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
        TTool::getApplication()->getCurrentSelection()->getSelection());
    if (selection) selection->selectNone();

    std::set<int> indexes = m_indexes;
    deleteStrokesWithoutUndo(image, indexes);

    removeLevelAndFrameIfNeeded();

    TTool::getApplication()->getCurrentXsheet()->notifyXsheetChanged();
    notifyImageChanged();
  }

  void redo() const override {
    insertLevelAndFrameIfNeeded();

    TVectorImageP image   = m_level->getFrame(m_frameId, true);
    std::set<int> indexes = m_indexes;

    pasteStrokesWithoutUndo(image, indexes, m_data.get(), m_sceneHandle);
    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();

    TTool::getApplication()->getCurrentXsheet()->notifyXsheetChanged();
    notifyImageChanged();
  }

  int getSize() const override { return sizeof(*this); }
};

//--------------------------------------------------------------------

class RemoveEndpointsUndo final : public TUndo {
  TXshSimpleLevelP m_level;
  TFrameId m_frameId;
  std::vector<UndoVectorData> m_strokes;

public:
  RemoveEndpointsUndo(TXshSimpleLevel *level, const TFrameId &frameId,
                      std::vector<UndoVectorData> strokes)
      : m_level(level)
      , m_frameId(frameId)
      , m_strokes(strokes)

  {}

  ~RemoveEndpointsUndo() {
    int i;
    for (i = 0; i < (int)m_strokes.size(); i++) delete m_strokes[i].oldStroke;
  }

  void undo() const override {
    TVectorImageP vi = m_level->getFrame(m_frameId, true);
    int i;
    for (i = 0; i < (int)m_strokes.size(); i++) {
      TStroke *newS = new TStroke(*(m_strokes[i].oldStroke));
      newS->setId(m_strokes[i].oldStroke->getId());
      vi->restoreEndpoints(m_strokes[i].index, newS, m_strokes[i].offset);
    }
    StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
        TTool::getApplication()->getCurrentSelection()->getSelection());
    if (selection) selection->selectNone();

    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  void redo() const override {
    int i;
    TVectorImageP vi = m_level->getFrame(m_frameId, true);
    for (i = 0; i < (int)m_strokes.size(); i++) {
      TStroke *s = vi->removeEndpoints(m_strokes[i].index);
      delete s;
      // assert(s==m_strokes[i].second);
    }
    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  int getSize() const override { return sizeof(*this); }
};
//=============================================================================
// DeleteFramesUndo
//-----------------------------------------------------------------------------

class DeleteStrokesUndo : public TUndo {
protected:
  TXshSimpleLevelP m_level;
  TFrameId m_frameId;
  std::set<int> m_indexes;
  std::unique_ptr<StrokesData> m_data;
  TSceneHandleCore *m_sceneHandle;

public:
  DeleteStrokesUndo(TXshSimpleLevel *level, const TFrameId &frameId,
                    std::set<int> indexes, std::unique_ptr<StrokesData> data,
                    TSceneHandleCore *sceneHandle)
      : m_level(level)
      , m_frameId(frameId)
      , m_indexes(indexes)
      , m_data(std::move(data))
      , m_sceneHandle(sceneHandle) {}

  void undo() const override {
    std::set<int> indexes = m_indexes;
    TVectorImageP image   = m_level->getFrame(m_frameId, true);
    pasteStrokesWithoutUndo(image, indexes, m_data.get(), m_sceneHandle, false);
    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  void redo() const override {
    TVectorImageP image   = m_level->getFrame(m_frameId, true);
    std::set<int> indexes = m_indexes;
    deleteStrokesWithoutUndo(image, indexes);
  }

  int getSize() const override { return sizeof(*this); }
};

class OrderStrokesUndo : public TUndo {
protected:
  TXshSimpleLevelP m_level;
  TFrameId m_frameId;
  std::vector<int> m_oldIndexes;
  std::vector<int> m_newIndexes;

public:
  OrderStrokesUndo(TXshSimpleLevelP level, TFrameId frameId,
                   std::vector<int> oldIndexes, std::vector<int> newIndexes)
      : m_level(level)
      , m_frameId(frameId)
      , m_oldIndexes(oldIndexes)
      , m_newIndexes(newIndexes) {}

  ~OrderStrokesUndo() {}

  std::wstring getHistoryString() {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject",
                                            "Sort Vector Strokes With Palette "
                                            "Order Level : %1 Frame : %2")),
        {m_level->getName(), std::to_wstring(m_frameId.getNumber())});
  }

  void undo() const override {
    TVectorImageP vi = m_level->getFrame(m_frameId, true);
    if (!vi) return;
    vi->reOrderStrokes(m_newIndexes, m_oldIndexes);
    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  void redo() const override {
    TVectorImageP vi = m_level->getFrame(m_frameId, true);
    if (!vi) return;
    vi->reOrderStrokes(m_oldIndexes, m_newIndexes);
    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  int getSize() const override { return sizeof(*this); }
};

//=============================================================================
// CutStrokesUndo
//-----------------------------------------------------------------------------

class CutStrokesUndo final : public DeleteStrokesUndo {
public:
  CutStrokesUndo(TXshSimpleLevel *level, const TFrameId &frameId,
                 std::set<int> indexes, std::unique_ptr<StrokesData> data,
                 TSceneHandleCore *sceneHandle)
      : DeleteStrokesUndo(level, frameId, indexes, std::move(data),
                          sceneHandle) {}

  void redo() const override {
    TVectorImageP image   = m_level->getFrame(m_frameId, true);
    std::set<int> indexes = m_indexes;
    cutStrokesWithoutUndo(image, indexes);
  }
};

// The styles in the order they have in the palette.
std::vector<int> stylesInPaletteOrder(const std::set<int> &styles,
                                      const TPaletteP &palette) {
  std::vector<int> ordered;
  if (!palette) return std::vector<int>(styles.begin(), styles.end());
  for (int p = 0; p < palette->getPageCount(); p++) {
    TPalette::Page *page = palette->getPage(p);
    for (int s = 0; s < page->getStyleCount(); s++) {
      int id = page->getStyleId(s);
      if (styles.count(id)) ordered.push_back(id);
      if (ordered.size() == styles.size()) return ordered;
    }
  }
  assert(false);
  return ordered;
}

}  // namespace

//=============================================================================
//
// StrokeSelection ctor/dtor
//
//-----------------------------------------------------------------------------

StrokeSelection::StrokeSelection()
    : m_groupCommand(new TGroupCommand())
    , m_sceneHandle()
    , m_updateSelectionBBox(false) {
  m_groupCommand->setSelection(this);
}

//-----------------------------------------------------------------------------

StrokeSelection::~StrokeSelection() {}

//-----------------------------------------------------------------------------

StrokeSelection::StrokeSelection(const StrokeSelection &other)
    : m_vi(other.m_vi)
    , m_indexes(other.m_indexes)
    , m_selectionOrder(other.m_selectionOrder)
    , m_groupCommand(new TGroupCommand())
    , m_sceneHandle(other.m_sceneHandle)
    , m_updateSelectionBBox(other.m_updateSelectionBBox) {
  m_groupCommand->setSelection(this);
}

//-----------------------------------------------------------------------------

StrokeSelection &StrokeSelection::operator=(const StrokeSelection &other) {
  m_vi                  = other.m_vi;
  m_indexes             = other.m_indexes;
  m_selectionOrder      = other.m_selectionOrder;
  m_sceneHandle         = other.m_sceneHandle;
  m_updateSelectionBBox = other.m_updateSelectionBBox;

  return *this;
}

//-----------------------------------------------------------------------------

void StrokeSelection::select(int index, bool on) {
  if (m_selectionOrder.size() != m_indexes.size())
    m_selectionOrder = selectionOrder();
  if (on) {
    if (m_indexes.insert(index).second) m_selectionOrder.push_back(index);
  } else {
    m_indexes.erase(index);
    m_selectionOrder.erase(
        std::remove(m_selectionOrder.begin(), m_selectionOrder.end(), index),
        m_selectionOrder.end());
  }
}

void StrokeSelection::toggle(int index) { select(index, !isSelected(index)); }

//=============================================================================
//
// removeEndpoints
//
//-----------------------------------------------------------------------------

void StrokeSelection::removeEndpoints() {
  if (!m_vi) return;
  if (m_indexes.empty()) return;

  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject",
            "The selection cannot be updated. It is not editable.")));
    return;
  }

  std::vector<UndoVectorData> undoData;

  m_vi->findRegions();
  for (auto const &e : m_indexes) {
    double offset;
    TStroke *s = m_vi->removeEndpoints(e, &offset);
    UndoVectorData undoStroke;

    undoStroke.index   = e;
    undoStroke.oldStroke = s;
    undoStroke.offset    = offset;

    if (s) undoData.push_back(undoStroke);
  }
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  TXshSimpleLevel *level =
      TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
  if (!undoData.empty())
    TUndoManager::manager()->add(
        new RemoveEndpointsUndo(level, tool->getCurrentFid(), undoData));

  m_updateSelectionBBox = true;
  tool->notifyImageChanged();
  m_updateSelectionBBox = false;
}

//=============================================================================
//
// sortWithPaletteOrder
//
//-----------------------------------------------------------------------------

void StrokeSelection::sortWithPaletteOrder() {
  if (!m_vi) return;
  if (m_indexes.empty()) return;

  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject",
            "The selection cannot be updated. It is not editable.")));
    return;
  }
  
  TPalette *palette = m_vi->getPalette();
  TTool *tool       = TTool::getApplication()->getCurrentTool()->getTool();

  std::map<int, int> originalIndexToStyle;
  std::set<int> styles;
  std::vector<int> oldOrder;
  for (auto index : m_indexes) {
    TStroke *stroke = m_vi->getStroke(index);
    if (m_vi->isStrokeGrouped(index)) continue; 
    oldOrder.push_back(index);
    int styleId     = stroke->getStyle();
    styles.insert(stroke->getStyle());
    originalIndexToStyle[index] = styleId;
  }
  if (originalIndexToStyle.empty()) return;
  // Sort Styles
  const std::vector<int> styleOrder = stylesInPaletteOrder(styles, palette);
  // Build map from style to it's order
  std::map<int, int> styleIndexMap;
  for (int i = 0; i < (int)styleOrder.size(); ++i) {
    styleIndexMap[styleOrder[i]] = i;
  }
  auto orderOf = [&](int style) {
    auto it = styleIndexMap.find(style);
    return it == styleIndexMap.end() ? -1 : it->second;
  };
  // Sort indexes by palette order
  std::vector<int> newOrder = oldOrder;
  std::stable_sort(newOrder.begin(), newOrder.end(), [&](int a, int b) {
    return orderOf(originalIndexToStyle[a]) > orderOf(originalIndexToStyle[b]);
  });
  // Remove don't need indexes
  std::vector<int> oldIndexes, newIndexes;
  for (int i = 0; i < oldOrder.size(); i++) {
    if (oldOrder[i] != newOrder[i]) {
      oldIndexes.push_back(newOrder[i]);
      newIndexes.push_back(oldOrder[i]);
    }
  }
  // Do reorder
  if (oldIndexes.empty()) return;
  m_vi->reOrderStrokes(oldIndexes, newIndexes);

  TXshSimpleLevel *level =
          TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
  TUndoManager::manager()->add(new OrderStrokesUndo(
      level, tool->getCurrentFid(), oldIndexes, newIndexes));

  m_updateSelectionBBox = true;
  tool->notifyImageChanged();
  m_updateSelectionBBox = false;
}

//=============================================================================
//
// selectAll
//
//-----------------------------------------------------------------------------

void StrokeSelection::selectAll() {
  if (!m_vi) return;

  int sCount = int(m_vi->getStrokeCount());

  for (int s = 0; s < sCount; ++s) {
    m_indexes.insert(s);
  }

  StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
      TTool::getApplication()->getCurrentSelection()->getSelection());
  if (selection) selection->notifyView();
  TTool::getApplication()
      ->getCurrentTool()
      ->notifyToolChanged();  // Refreshes toolbar values
}

//=============================================================================
//
// deleteStrokes
//
//-----------------------------------------------------------------------------

void StrokeSelection::deleteStrokes() {
  if (!m_vi) return;
  if (m_indexes.empty()) return;
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  if (!tool) return;

  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject",
            "The selection cannot be deleted. It is not editable.")));
    return;
  }

  bool isSpline = tool->getApplication()->getCurrentObject()->isSpline();
  TUndo *undo;
  if (isSpline)
    undo = new ToolUtils::UndoPath(
        tool->getXsheet()->getStageObject(tool->getObjectId())->getSpline());

  std::unique_ptr<StrokesData> data(new StrokesData());
  data->setImage(m_vi, m_indexes);
  std::set<int> oldIndexes = m_indexes;
  deleteStrokesWithoutUndo(m_vi, m_indexes);

  if (!isSpline) {
    TXshSimpleLevel *level =
        TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
    TUndoManager::manager()->add(
        new DeleteStrokesUndo(level, tool->getCurrentFid(), oldIndexes,
                              std::move(data), m_sceneHandle));
  } else {
    assert(undo);
    if (undo) TUndoManager::manager()->add(undo);
  }
}

//=============================================================================
//
// StrokeSelection::copy()
//
//-----------------------------------------------------------------------------

void StrokeSelection::copy() {
  if (m_indexes.empty()) return;
  copyStrokesWithoutUndo(m_vi, m_indexes);
}

//=============================================================================
//
// StrokeSelection::saveAsCustomVectorBrush()
//
//-----------------------------------------------------------------------------

void StrokeSelection::saveAsCustomVectorBrush() {
  TToolServices::instance()->saveVectorBrush(this);
}

//-----------------------------------------------------------------------------

void StrokeSelection::saveVectorSelectionAs() {
  TToolServices::instance()->saveVectorSelectionAs(this);
}

//=============================================================================
//
// StrokeSelection::paste()
//
//-----------------------------------------------------------------------------

void StrokeSelection::paste() {
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  if (!tool) return;
  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject", "The selection cannot be pasted. It is not editable.")));
    return;
  }

  if (TTool::getApplication()->getCurrentObject()->isSpline()) {
    const std::unique_ptr<TClipboardData> data = copyOfClipboard();
    const StrokesData *stData = dynamic_cast<const StrokesData *>(data.get());
    if (!stData) return;
    TVectorImageP splineImg = tool->getImage(true);
    TVectorImageP img       = stData->m_image;
    if (!splineImg || !img) return;

    TThread::MutexLocker lock(splineImg->getMutex());
    TUndo *undo = new ToolUtils::UndoPath(
        tool->getXsheet()->getStageObject(tool->getObjectId())->getSpline());
    while (splineImg->getStrokeCount() > 0) splineImg->deleteStroke(0);

    TStroke *stroke = img->getStroke(0);
    splineImg->addStroke(new TStroke(*stroke), false);
    TUndoManager::manager()->add(undo);
    tool->notifyImageChanged();
    tool->invalidate();
    return;
  }

  TVectorImageP tarImg = tool->touchImage();
  if (!tarImg) return;
  TPaletteP palette       = tarImg->getPalette();
  TPaletteP oldPalette    = new TPalette();
  if (palette) oldPalette = palette->clone();
  std::unique_ptr<TClipboardData> data = copyOfClipboard();
  bool isPaste =
      pasteStrokesWithoutUndo(tarImg, m_indexes, data.get(), m_sceneHandle);
  if (isPaste) {
    TXshSimpleLevel *level =
        TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
    TUndoManager::manager()->add(new PasteStrokesUndo(
        level, tool->getCurrentFid(), m_indexes, std::move(data), oldPalette,
        m_sceneHandle, tool->m_isFrameCreated, tool->m_isLevelCreated));
    m_updateSelectionBBox = isPaste;
  }
  tool->notifyImageChanged();
  tool->getApplication()
      ->getPaletteController()
      ->getCurrentLevelPalette()
      ->notifyPaletteChanged();
  m_updateSelectionBBox = false;
  tool->invalidate();
}

//=============================================================================
//
// StrokeSelection::cut()
//
//-----------------------------------------------------------------------------

void StrokeSelection::cut() {
  if (m_indexes.empty()) return;
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  if (!tool) return;

  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP(
            "QObject",
            "The selection cannot be deleted. It is not editable.")));
    return;
  }

  bool isSpline = tool->getApplication()->getCurrentObject()->isSpline();
  TUndo *undo;
  if (isSpline)
    undo = new ToolUtils::UndoPath(
        tool->getXsheet()->getStageObject(tool->getObjectId())->getSpline());

  std::unique_ptr<StrokesData> data(new StrokesData());
  data->setImage(m_vi, m_indexes);
  std::set<int> oldIndexes = m_indexes;
  cutStrokesWithoutUndo(m_vi, m_indexes);
  if (!isSpline) {
    TXshSimpleLevel *level =
        tool->getApplication()->getCurrentLevel()->getSimpleLevel();
    TUndoManager::manager()->add(
        new CutStrokesUndo(level, tool->getCurrentFid(), oldIndexes,
                           std::move(data), m_sceneHandle));
  } else {
    assert(undo);
    if (undo) TUndoManager::manager()->add(undo);
  }
}

//=============================================================================
//
// enableCommands
//
//-----------------------------------------------------------------------------

void StrokeSelection::enableCommands() {
  enableCommand(this, MI_Clear, &StrokeSelection::deleteStrokes);
  enableCommand(this, MI_Cut, &StrokeSelection::cut);
  enableCommand(this, MI_Copy, &StrokeSelection::copy);
  enableCommand(this, MI_Paste, &StrokeSelection::paste);
  enableCommand(this, MI_SaveAsCustomVectorBrush,
                &StrokeSelection::saveAsCustomVectorBrush);

  enableCommand(m_groupCommand.get(), MI_Group, &TGroupCommand::group);
  enableCommand(m_groupCommand.get(), MI_Ungroup, &TGroupCommand::ungroup);
  enableCommand(m_groupCommand.get(), MI_BringToFront, &TGroupCommand::front);
  enableCommand(m_groupCommand.get(), MI_BringForward, &TGroupCommand::forward);
  enableCommand(m_groupCommand.get(), MI_SendBack, &TGroupCommand::back);
  enableCommand(m_groupCommand.get(), MI_SendBackward,
                &TGroupCommand::backward);
  enableCommand(m_groupCommand.get(), MI_EnterGroup,
                &TGroupCommand::enterGroup);
  enableCommand(m_groupCommand.get(), MI_ExitGroup, &TGroupCommand::exitGroup);

  enableCommand(this, MI_RemoveEndpoints, &StrokeSelection::removeEndpoints);
  enableCommand(this, MI_SortWithPaletteOrder, &StrokeSelection::sortWithPaletteOrder);
  enableCommand(this, MI_SelectAll, &StrokeSelection::selectAll);
  enableCommand(this, MI_AlignLeft, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_LEFT);
  enableCommand(this, MI_AlignRight, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_RIGHT);
  enableCommand(this, MI_AlignTop, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_TOP);
  enableCommand(this, MI_AlignBottom, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_BOTTOM);
  enableCommand(this, MI_AlignCenterHorizontal, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_CENTER_H);
  enableCommand(this, MI_AlignCenterVertical, &StrokeSelection::alignStrokes,
                VectorAlignment::ALIGN_CENTER_V);
  enableCommand(this, MI_DistributeHorizontal, &StrokeSelection::alignStrokes,
                VectorAlignment::DISTRIBUTE_H);
  enableCommand(this, MI_DistributeVertical, &StrokeSelection::alignStrokes,
                VectorAlignment::DISTRIBUTE_V);
}

//===================================================================
namespace {
//===================================================================

class UndoSetStrokeStyle final : public TUndo {
  TVectorImageP m_image;
  std::vector<int> m_strokeIndexes;
  std::vector<int> m_oldStyles;
  int m_newStyle;

public:
  UndoSetStrokeStyle(TVectorImageP image, int newStyle)
      : m_image(image), m_newStyle(newStyle) {}

  void addStroke(TStroke *stroke) {
    m_strokeIndexes.push_back(m_image->getStrokeIndex(stroke));
    m_oldStyles.push_back(stroke->getStyle());
  }

  void undo() const override {
    UINT size = m_strokeIndexes.size();
    assert(size == m_oldStyles.size());

    for (UINT i = 0; i != size; i++) {
      int index = m_strokeIndexes[i];
      if (index != -1 && index < (int)m_image->getStrokeCount())
        m_image->getStroke(index)->setStyle(m_oldStyles[i]);
    }

    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  void redo() const override {
    UINT size = m_strokeIndexes.size();
    assert(size == m_oldStyles.size());

    for (UINT i = 0; i != size; i++) {
      int index = m_strokeIndexes[i];
      if (index != -1 && index < (int)m_image->getStrokeCount())
        m_image->getStroke(index)->setStyle(m_newStyle);
    }

    TTool::getApplication()->getCurrentTool()->getTool()->notifyImageChanged();
  }

  int getSize() const override {
    return sizeof(*this) +
           m_strokeIndexes.capacity() * sizeof(m_strokeIndexes[0]) +
           m_oldStyles.capacity() * sizeof(m_oldStyles[0]);
  }
};

}  // namespace

//=============================================================================
//
// changeColorStyle
//
//-----------------------------------------------------------------------------

void StrokeSelection::changeColorStyle(int styleIndex) {
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  if (!tool) return;
  TVectorImageP img(tool->getImage(true));
  if (!img) return;
  TPalette *palette = img->getPalette();
  TColorStyle *cs   = palette->getStyle(styleIndex);
  if (!cs->isStrokeStyle()) return;
  if (m_indexes.empty()) return;

  UndoSetStrokeStyle *undo = new UndoSetStrokeStyle(img, styleIndex);
  std::set<int>::iterator it;
  for (it = m_indexes.begin(); it != m_indexes.end(); ++it) {
    int index = *it;
    assert(0 <= index && index < (int)img->getStrokeCount());
    TStroke *stroke = img->getStroke(index);
    undo->addStroke(stroke);
    stroke->setStyle(styleIndex);
  }

  tool->notifyImageChanged();
  TUndoManager::manager()->add(undo);
}

//-----------------------------------------------------------------------------

bool StrokeSelection::isEditable() {
  TTool::Application *app = TTool::getApplication();
  TXshSimpleLevel *level  = app->getCurrentLevel()->getSimpleLevel();

  TFrameHandleCore *frame = app->getCurrentFrame();
  bool filmstrip      = frame->isEditingLevel();

  if (level) {
    if (level->isReadOnly()) return false;

    TFrameId frameId = app->getCurrentTool()->getTool()->getCurrentFid();
    if (level->isFrameReadOnly(frameId)) return false;
  }

  if (!filmstrip) {
    int colIndex = app->getCurrentTool()->getTool()->getColumnIndex();
    int rowIndex = frame->getFrame();
    if (app->getCurrentTool()->getTool()->isColumnLocked(colIndex))
      return false;

    TXsheet *xsh      = app->getCurrentXsheet()->getXsheet();
    TStageObject *obj = xsh->getStageObject(TStageObjectId::ColumnId(colIndex));
    // Test for Mesh-deformed levels
    const TStageObjectId &parentId = obj->getParent();
    if (parentId.isColumn() && obj->getParentHandle()[0] != 'H') {
      TXshSimpleLevel *parentSl =
          xsh->getCell(rowIndex, parentId.getIndex()).getSimpleLevel();
      if (parentSl && parentSl->getType() == MESH_XSHLEVEL) return false;
    }
  }

  return true;
}

// Adapted from manongjohn's Tahoma2D PR #1275. A selected group is one
// alignment object, including every member below the currently entered group.
namespace {
struct AlignmentObject {
  std::vector<int> strokes;
  TRectD box;
};

std::vector<AlignmentObject> alignmentObjects(const TVectorImageP &vi,
                                              const std::vector<int> &order) {
  std::vector<AlignmentObject> objects;
  std::set<int> included;
  int depth = vi->isInsideGroup();
  for (int index : order) {
    if (index < 0 || index >= (int)vi->getStrokeCount() ||
        included.count(index) || !vi->isEnteredGroupStroke(index))
      continue;
    AlignmentObject object;
    object.strokes.push_back(index);
    object.box = vi->getStroke(index)->getBBox();
    included.insert(index);
    if (vi->getGroupDepth(index) > depth) {
      for (int i = 0; i < (int)vi->getStrokeCount(); ++i) {
        if (included.count(i) || !vi->isEnteredGroupStroke(i) ||
            vi->getCommonGroupDepth(index, i) <= depth)
          continue;
        object.strokes.push_back(i);
        object.box += vi->getStroke(i)->getBBox();
        included.insert(i);
      }
    }
    objects.push_back(object);
  }
  return objects;
}

class AlignStrokesUndo final : public ToolUtils::TToolUndo {
  std::vector<int> m_indexes;
  std::vector<std::unique_ptr<TStroke>> m_before, m_after;
  std::vector<TFilledRegionInf> m_beforeRegions, m_afterRegions;

  void apply(bool forward) const {
    TVectorImageP vi = m_level->getFrame(m_frameId, true);
    if (!vi) return;
    TThread::MutexLocker lock(vi->getMutex());
    const auto &target = forward ? m_after : m_before;
    std::vector<std::unique_ptr<TStroke>> previous;
    std::vector<TStroke *> previousPtrs;
    for (size_t i = 0; i < m_indexes.size(); ++i) {
      int index = m_indexes[i];
      if (index < 0 || index >= (int)vi->getStrokeCount()) return;
      TStroke *stroke = vi->getStroke(index);
      if (stroke->getControlPointCount() != target[i]->getControlPointCount())
        return;
      previous.emplace_back(new TStroke(*stroke));
      previousPtrs.push_back(previous.back().get());
    }
    vi->findRegions();
    for (size_t i = 0; i < m_indexes.size(); ++i) {
      TStroke *stroke = vi->getStroke(m_indexes[i]);
      for (int j = 0; j < stroke->getControlPointCount(); ++j)
        stroke->setControlPoint(j, target[i]->getControlPoint(j));
    }
    vi->notifyChangedStrokes(m_indexes, previousPtrs);
    ImageUtils::assignFillingInformation(
        *vi, forward ? m_afterRegions : m_beforeRegions);
    lock.unlock();
    m_level->touchFrame(m_frameId);
    notifyImageChanged();
    TTool::Application *app = TTool::getApplication();
    TTool *tool             = app->getCurrentTool()->getTool();
    if (tool && TVectorImageP(tool->getImage(false)) == vi) {
      StrokeSelection *selection = dynamic_cast<StrokeSelection *>(
          app->getCurrentSelection()->getSelection());
      if (selection)
        selection->notifyAlignmentChanged();
      else
        tool->notifyImageChanged();
    }
    app->getCurrentXsheet()->notifyXsheetChanged();
  }

public:
  AlignStrokesUndo(TXshSimpleLevel *level, const TFrameId &fid,
                   const TVectorImageP &vi, const std::vector<int> &indexes)
      : TToolUndo(level, fid), m_indexes(indexes) {
    for (int index : indexes)
      m_before.emplace_back(new TStroke(*vi->getStroke(index)));
    ImageUtils::getFillingInformationOverlappingArea(vi, m_beforeRegions,
                                                     vi->getBBox());
  }
  void captureAfter(const TVectorImageP &vi) {
    for (int index : m_indexes)
      m_after.emplace_back(new TStroke(*vi->getStroke(index)));
    ImageUtils::getFillingInformationOverlappingArea(vi, m_afterRegions,
                                                     vi->getBBox());
  }
  void undo() const override { apply(false); }
  void redo() const override { apply(true); }
  int getSize() const override {
    int size = sizeof(*this);
    for (const auto &stroke : m_before)
      size += 2 * (sizeof(TStroke) +
                   stroke->getControlPointCount() * sizeof(TThickPoint));
    return size + (m_beforeRegions.size() + m_afterRegions.size()) *
                      sizeof(TFilledRegionInf);
  }
  std::wstring getHistoryString() override {
    return uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject", "Align and Distribute Vector Strokes"));
  }
};
}  // namespace

std::vector<int> StrokeSelection::selectionOrder() const {
  std::vector<int> order;
  std::set<int> remaining = m_indexes;
  for (int index : m_selectionOrder)
    if (remaining.erase(index)) order.push_back(index);
  // Existing callers can populate the set directly (paste, select all, etc.).
  order.insert(order.end(), remaining.begin(), remaining.end());
  return order;
}

void StrokeSelection::notifyAlignmentChanged() {
  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  if (!tool) return;
  m_updateSelectionBBox = true;
  tool->notifyImageChanged();
  m_updateSelectionBBox = false;
}

void StrokeSelection::alignStrokes(VectorAlignment::Type type) {
  using namespace VectorAlignment;
  TTool::Application *app = TTool::getApplication();
  TTool *tool             = app->getCurrentTool()->getTool();
  TXshSimpleLevel *level  = app->getCurrentLevel()->getSimpleLevel();
  if (!m_vi || isEmpty() || !tool || !tool->isEnabled() || !level ||
      app->getCurrentObject()->isSpline() || tool->isDragging())
    return;
  if (TVectorImageP(tool->getImage(false)) != m_vi) return;
  // These commands operate on the displayed drawing only. Multi-frame/level
  // selection has different semantics and is deliberately left to its tool.
  VectorSelectionTool *selectionTool =
      dynamic_cast<VectorSelectionTool *>(tool);
  if (!selectionTool || selectionTool->isLevelType() ||
      selectionTool->isSelectedFramesType())
    return;
  if (!isEditable()) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject", "The selection is not editable.")));
    return;
  }
  TThread::MutexLocker lock(m_vi->getMutex());
  auto objects = alignmentObjects(m_vi, selectionOrder());
  std::vector<TRectD> boxes;
  for (const auto &object : objects) boxes.push_back(object.box);
  Method method = tool->getAlignMethod();
  TRectD camera;
  if (method == CAMERA_AREA) {
    ToonzScene *scene = app->getCurrentScene()->getScene();
    if (!scene || !scene->getCurrentCamera()) return;
    camera = scene->getCurrentCamera()->getStageRect();
    if (!app->getCurrentFrame()->isEditingLevel()) {
      int col      = app->getCurrentColumn()->getColumnIndex();
      TXsheet *xsh = tool->getXsheet();
      if (!xsh || col < 0) return;
      int frame = app->getCurrentFrame()->getFrameIndex();
      TAffine levelAff =
          xsh->getPlacement(TStageObjectId::ColumnId(col), frame);
      if (std::abs(levelAff.det()) < 1e-12) return;
      TAffine cameraAff = xsh->getPlacement(
          TStageObjectId::CameraId(xsh->getCameraColumnIndex()), frame);
      // Align to the camera's axis-aligned bounds in drawing coordinates.
      camera = (levelAff.inv() * cameraAff) * camera;
    }
  }
  auto deltas = offsets(boxes, type, method, camera);
  std::vector<int> indexes;
  for (size_t i = 0; i < objects.size(); ++i)
    if (deltas[i] != TPointD())
      indexes.insert(indexes.end(), objects[i].strokes.begin(),
                     objects[i].strokes.end());
  if (indexes.empty()) return;
  m_vi->findRegions();
  auto undo = std::make_unique<AlignStrokesUndo>(level, tool->getCurrentFid(),
                                                 m_vi, indexes);
  std::vector<std::unique_ptr<TStroke>> previous;
  std::vector<TStroke *> previousPtrs;
  for (size_t i = 0; i < objects.size(); ++i) {
    if (deltas[i] == TPointD()) continue;
    for (int index : objects[i].strokes) {
      TStroke *stroke = m_vi->getStroke(index);
      previous.emplace_back(new TStroke(*stroke));
      previousPtrs.push_back(previous.back().get());
      stroke->transform(TTranslation(deltas[i]));
    }
  }
  m_vi->notifyChangedStrokes(indexes, previousPtrs);
  undo->captureAfter(m_vi);
  lock.unlock();
  TUndoManager::manager()->add(undo.release());
  notifyAlignmentChanged();
  app->getCurrentXsheet()->notifyXsheetChanged();
}
