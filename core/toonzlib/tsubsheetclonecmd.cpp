

#include "toonz/tsubsheetcmd.h"

// TnzLib includes
#include "toonz/childstack.h"
#include "toonz/fxdag.h"
#include "toonz/imagemanager.h"
#include "toonz/hook.h"
#include "toonz/levelset.h"
#include "toonz/namebuilder.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshlevelcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshpalettelevel.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundlevel.h"

// TnzBase includes
#include "tdoubleparam.h"
#include "tfx.h"
#include "tfxattributes.h"
#include "tparamcontainer.h"
#include "tparamset.h"

// TnzCore includes
#include "tconvert.h"
#include "timage.h"
#include "tpalette.h"
#include "tsound_io.h"
#include "tstroke.h"
#include "tsystem.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <memory>

namespace {

void getColumnLinkedFxs(TFx *startFx, TFx *newStartFx,
                        std::map<TFx *, TFx *> &fxs) {
  int i, outputNodeCount = 0;
  for (i = 0; i < startFx->getOutputConnectionCount(); i++) {
    TFx *outputFx = startFx->getOutputConnection(i)->getOwnerFx();
    if (fxs.count(outputFx)) continue;
    if (dynamic_cast<TOutputFx *>(outputFx)) {
      outputNodeCount++;
      continue;
    }
    TFxPort *port = newStartFx->getOutputConnection(i - outputNodeCount);
    if (!port) continue;
    TFx *newOutputFx = port->getOwnerFx();
    fxs[outputFx]    = newOutputFx;
    getColumnLinkedFxs(outputFx, newOutputFx, fxs);
  }
}

//------------------------------------------------------

template <typename ParamCont>
void setGrammerToParams(const ParamCont *cont,
                        const TSyntax::Grammar *grammer) {
  for (int p = 0; p != cont->getParamCount(); ++p) {
    TParam &param = *cont->getParam(p);
    if (TDoubleParam *dp = dynamic_cast<TDoubleParam *>(&param))
      dp->setGrammar(grammer);
    else if (TParamSet *paramSet = dynamic_cast<TParamSet *>(&param))
      setGrammerToParams(paramSet, grammer);
  }
}

//-----------------------------------------------------------------------------

void cloneNotColumnLinkedFxsAndOutputsFx(TXsheet *xsh, TXsheet *newXsh,
                                         std::map<TFx *, TFx *> &fxTable) {
  int columnCount = xsh->getColumnCount();
  assert(newXsh->getColumnCount() == columnCount);

  // Riempio un mapping (fx del vecchio xsheet -> fx del nuovo xsheet)
  std::map<TFx *, TFx *> clonedFxs;
  int i;
  for (i = 0; i < columnCount; i++) {
    TXshColumn *xshColumn = xsh->getColumn(i);

    TFx *columnFx    = xshColumn->getFx();
    TFx *newColumnFx = newXsh->getColumn(i)->getFx();

    if (columnFx && newColumnFx)
      getColumnLinkedFxs(columnFx, newColumnFx, clonedFxs);
  }

  FxDag *fxDag    = xsh->getFxDag();
  FxDag *newFxDag = newXsh->getFxDag();

  // aggiungo nel mapping tutti gli effetti che non sono connessi da un cammino
  // con una colonna
  std::vector<TFx *> fxs, newFxs;
  fxDag->getFxs(fxs);
  newFxDag->getFxs(newFxs);
  // the fxs and their clones
  std::vector<std::pair<TFx *, TFx *>> notColumnLinkedClonedFxs;
  if (fxs.size() > newFxs.size()) {
    for (i = 0; i < fxs.size(); i++) {
      TFx *fx = fxs[i];
      if (clonedFxs.count(fx)) continue;
      TFx *newFx = fx->clone(false);
      newFxDag->getInternalFxs()->addFx(newFx);
      if (fxDag->getTerminalFxs()->containsFx(fx))
        newFxDag->getTerminalFxs()->addFx(newFx);
      // if the fx has not unique name then let assignUniqueId() set the default
      // name
      if (newFx->getName() == newFx->getFxId()) newFx->setName(L"");
      newFxDag->assignUniqueId(newFx);
      clonedFxs[fx] = newFx;
      notColumnLinkedClonedFxs.push_back(std::make_pair(fx, newFx));
    }
  }

  // Aggiungo tutti gli outputFx mancanti
  for (i = 0; i < fxDag->getOutputFxCount(); i++) {
    if (i >= newFxDag->getOutputFxCount()) newFxDag->addOutputFx();
    newFxDag->getOutputFx(i)->getAttributes()->setDagNodePos(
        fxDag->getOutputFx(i)->getAttributes()->getDagNodePos());
  }

  // connetto tutti i nuovi effetti aggiunti
  for (i = 0; i < notColumnLinkedClonedFxs.size(); i++) {
    TFx *fx    = notColumnLinkedClonedFxs[i].first;
    TFx *newFx = notColumnLinkedClonedFxs[i].second;
    int j;
    for (j = 0; j < fx->getInputPortCount(); j++) {
      TFx *inputFx = fx->getInputPort(j)->getFx();
      if (!inputFx) continue;
      if (dynamic_cast<TXsheetFx *>(inputFx))
        newFx->getInputPort(j)->setFx(newFxDag->getXsheetFx());
      else {
        TFx *newInputFx = clonedFxs[inputFx];
        if (!newInputFx) continue;
        newFx->getInputPort(j)->setFx(newInputFx);
      }
    }
    for (j = 0; j < fx->getOutputConnectionCount(); j++) {
      TFxPort *outputPort = fx->getOutputConnection(j);
      TFx *outputFx       = outputPort->getOwnerFx();
      int k, index = 0;
      if (TOutputFx *outFx = dynamic_cast<TOutputFx *>(outputFx)) continue;

      index = 0;
      for (k = 0; k < outputFx->getInputPortCount(); k++) {
        if (outputFx->getInputPort(k) == outputPort) index = k;
      }
      TFx *newOutputFx = clonedFxs[outputFx];
      newOutputFx->getInputPort(index)->setFx(newFx);
    }
  }
  // Connetto tutti gli output
  for (i = 0; i < fxDag->getOutputFxCount(); i++) {
    TOutputFx *outputFx    = fxDag->getOutputFx(i);
    TOutputFx *newOutputFx = newFxDag->getOutputFx(i);
    TFx *inputFx           = outputFx->getInputPort(0)->getFx();
    if (!inputFx) continue;
    if (dynamic_cast<TXsheetFx *>(inputFx))
      newOutputFx->getInputPort(0)->setFx(newFxDag->getXsheetFx());
    else if (TLevelColumnFx *levelFx =
                 dynamic_cast<TLevelColumnFx *>(inputFx)) {
      int index       = levelFx->getColumnIndex();
      TFx *newInputFx = newXsh->getColumn(index)->getFx();
      newOutputFx->getInputPort(0)->setFx(newInputFx);
    } else if (TZeraryColumnFx *zeraryFx =
                   dynamic_cast<TZeraryColumnFx *>(inputFx)) {
      int index       = zeraryFx->getColumnIndex();
      TFx *newInputFx = newXsh->getColumn(index)->getFx();
      newOutputFx->getInputPort(0)->setFx(newInputFx);
    } else {
      TFx *newInputFx = clonedFxs[inputFx];
      newOutputFx->getInputPort(0)->setFx(newInputFx);
    }
  }

  // reset grammers for all parameters of cloned fxs
  // or they fails to refer to other parameters via expression
  TSyntax::Grammar *grammer = newXsh->getStageObjectTree()->getGrammar();
  std::map<TFx *, TFx *>::const_iterator it;
  for (it = clonedFxs.begin(); it != clonedFxs.end(); ++it) {
    setGrammerToParams(it->second->getParams(), grammer);

    // register to the fx table for expression management
    fxTable[it->first] = it->second;
  }
}

//-----------------------------------------------------------------------------

void cloneXsheetTStageObjectTree(TXsheet *xsh, TXsheet *newXsh) {
  std::set<TStageObjectId> pegbarIds;
  TStageObjectTree *tree    = xsh->getStageObjectTree();
  TStageObjectTree *newTree = newXsh->getStageObjectTree();
  // Ricostruisco l'intero albero
  int i;
  for (i = 0; i < tree->getStageObjectCount(); i++) {
    TStageObject *stageObject    = tree->getStageObject(i);
    TStageObjectId id            = stageObject->getId();
    TStageObject *newStageObject = newXsh->getStageObject(id);
    if (id.isCamera()) {
      TCamera *camera              = stageObject->getCamera();
      *newStageObject->getCamera() = *camera;
    }
    // Gestisco le spline delle colonne in modo differente perche' sono state
    // gia' settate.
    TStageObjectSpline *spline = newStageObject->getSpline();
    TStageObjectParams *data   = stageObject->getParams();
    newStageObject->assignParams(data);
    delete data;
    newStageObject->setParent(xsh->getStageObjectParent(id));
    if (id.isColumn() && spline) newStageObject->setSpline(spline);

    // Gestisco le spline che non sono di colonna (spline di camera)
    TStageObjectSpline *oldSpline = stageObject->getSpline();
    if (oldSpline && !id.isColumn()) {
      TStageObjectSpline *newSpline = newTree->createSpline();
      newSpline->addRef();
      newSpline->setStroke(new TStroke(*oldSpline->getStroke()));
      newStageObject->setSpline(newSpline);
    }
  }
}

//-----------------------------------------------------------------------------

std::wstring uniqueLevelName(ToonzScene *scene, const std::wstring &base) {
  std::unique_ptr<NameBuilder> nameBuilder(NameBuilder::getBuilder(base));
  for (;;) {
    const std::wstring name = nameBuilder->getNext();
    if (!scene->getLevelSet()->getLevel(name)) return name;
  }
}

//-----------------------------------------------------------------------------

TFilePath uniqueCodedPath(ToonzScene *scene, const TFilePath &srcPath,
                          const std::wstring &levelName) {
  TFilePath decoded;
  if (srcPath.isEmpty())
    decoded = TFilePath(levelName);
  else {
    decoded = scene->decodeFilePath(srcPath);
    decoded = decoded.withName(levelName);
  }

  std::unique_ptr<NameBuilder> nameBuilder(
      NameBuilder::getBuilder(decoded.getWideName()));
  for (;;) {
    const std::wstring name = nameBuilder->getNext();
    TFilePath fp            = decoded.withName(name);
    if (TSystem::doesExistFileOrLevel(fp)) continue;
    if (scene->getLevelSet()->getLevel(*scene, fp)) continue;
    return scene->codeFilePath(fp);
  }
}

//-----------------------------------------------------------------------------

// Formats that cannot be written (mp3, ogg...) are saved as wav
TFilePath uniqueSoundPath(ToonzScene *scene, const TFilePath &srcPath,
                          const std::wstring &levelName) {
  TFilePath path = srcPath;
  if (!path.isEmpty()) {
    std::vector<std::string> writableFormats;
    TSoundTrackWriter::getSupportedFormats(writableFormats);
    if (std::find(writableFormats.begin(), writableFormats.end(),
                  toLower(path.getType())) == writableFormats.end())
      path = path.withType("wav");
  }
  return uniqueCodedPath(scene, path, levelName);
}

//-----------------------------------------------------------------------------

TXshSimpleLevel *cloneSimpleLevel(TXshSimpleLevel *srcSl) {
  if (!srcSl || srcSl->getPath().isUneditable()) return srcSl;

  ToonzScene *scene   = srcSl->getScene();
  const int levelType = srcSl->getType();
  const std::wstring dstName =
      uniqueLevelName(scene, srcSl->getName() + L"_clone");

  TXshSimpleLevel *dstSl =
      scene->createNewLevel(levelType, dstName)->getSimpleLevel();
  if (!srcSl->getPath().isEmpty())
    dstSl->setPath(uniqueCodedPath(scene, srcSl->getPath(), dstSl->getName()));
  dstSl->clonePropertiesFrom(srcSl);
  *dstSl->getHookSet() = *srcSl->getHookSet();

  if (srcSl->getPalette() &&
      (levelType == TZP_XSHLEVEL || levelType == PLI_XSHLEVEL ||
       levelType == MESH_XSHLEVEL)) {
    dstSl->setPalette(srcSl->getPalette()->clone());
    dstSl->getPalette()->setDirtyFlag(true);
  }

  const std::vector<TFrameId> fids = srcSl->getFids();
  for (const TFrameId &fid : fids) {
    TImageP img = srcSl->getFullsampledFrame(fid, ImageManager::dontPutInCache);
    if (!img) continue;
    dstSl->setFrame(fid, img->cloneImage());
  }

  dstSl->setDirtyFlag(true);
  return dstSl;
}

//-----------------------------------------------------------------------------

TXshPaletteLevel *clonePaletteLevel(TXshPaletteLevel *srcPl) {
  if (!srcPl) return srcPl;

  ToonzScene *scene = srcPl->getScene();
  const std::wstring dstName =
      uniqueLevelName(scene, srcPl->getName() + L"_clone");
  TXshPaletteLevel *dstPl =
      scene->createNewLevel(PLT_XSHLEVEL, dstName)->getPaletteLevel();
  if (srcPl->getPalette()) {
    dstPl->setPalette(srcPl->getPalette()->clone());
    dstPl->getPalette()->setDirtyFlag(true);
  }
  dstPl->setPath(uniqueCodedPath(scene, srcPl->getPath(), dstName));
  return dstPl;
}

//-----------------------------------------------------------------------------

TXshSoundLevel *cloneSoundLevel(TXshSoundLevel *srcSl) {
  if (!srcSl) return srcSl;

  ToonzScene *scene = srcSl->getScene();
  const std::wstring dstName =
      uniqueLevelName(scene, srcSl->getName() + L"_clone");

  TXshSoundLevel *dstSl =
      srcSl->getSoundTrack() ? srcSl->clone() : new TXshSoundLevel();
  dstSl->setName(dstName);
  dstSl->setType(srcSl->getType());
  dstSl->setScene(scene);
  dstSl->setFrameRate(srcSl->getFrameRate());
  dstSl->computeValues();
  dstSl->setPath(uniqueSoundPath(scene, srcSl->getPath(), dstName));
  scene->getLevelSet()->insertLevel(dstSl);
  return dstSl;
}

//-----------------------------------------------------------------------------

TXshLevel *cloneUsedLevel(TXshLevel *srcLevel) {
  if (!srcLevel) return srcLevel;
  if (TXshSimpleLevel *sl = srcLevel->getSimpleLevel())
    return cloneSimpleLevel(sl);
  if (TXshPaletteLevel *pl = srcLevel->getPaletteLevel())
    return clonePaletteLevel(pl);
  if (TXshSoundLevel *snd = srcLevel->getSoundLevel())
    return cloneSoundLevel(snd);
  return srcLevel;
}

//-----------------------------------------------------------------------------

// Puts copies of the columns, the fxs, the pegbars and the cameras of a sheet
// in a new, empty one. The levels are the same.
void copySheet(TXsheet *xsh, TXsheet *newXsh, const TXsheetCmdContext &ctx,
               const std::function<void()> &beforeExpressions = nullptr) {
  std::set<int> indices;
  for (int i = 0; i < xsh->getColumnCount(); i++) indices.insert(i);

  StageObjectsDataCore data;
  data.storeColumns(indices, xsh, 0);
  data.storeColumnFxs(indices, xsh, 0);
  std::list<int> restoredSplineIds;
  std::map<TStageObjectId, TStageObjectId> idTable;
  std::map<TFx *, TFx *> fxTable;
  data.restoreObjects(indices, restoredSplineIds, newXsh,
                      StageObjectsDataCore::eDoClone, idTable, fxTable);

  cloneNotColumnLinkedFxsAndOutputsFx(xsh, newXsh, fxTable);
  cloneXsheetTStageObjectTree(xsh, newXsh);
  if (beforeExpressions) beforeExpressions();

  newXsh->getFxDag()->getXsheetFx()->getAttributes()->setDagNodePos(
      xsh->getFxDag()->getXsheetFx()->getAttributes()->getDagNodePos());
  if (ctx.contentsMoved) ctx.contentsMoved(xsh, newXsh, true, idTable, fxTable);
}

//-----------------------------------------------------------------------------

// Clones the sub-xsheet, but not the sub-xsheets in it.
TXshChildLevel *cloneChildLevel(TXshChildLevel *cl,
                                const TXsheetCmdContext &ctx) {
  ToonzScene *scene        = cl->getScene();
  const std::wstring name  = uniqueLevelName(scene, cl->getName());
  TXshChildLevel *newLevel = new TXshChildLevel(name);
  newLevel->setScene(scene);
  copySheet(cl->getXsheet(), newLevel->getXsheet(), ctx);
  scene->getLevelSet()->insertLevel(newLevel);
  return newLevel;
}

//-----------------------------------------------------------------------------

void remapNestedChildren(TXsheet *xsh,
                         std::map<TXshChildLevel *, TXshChildLevel *> &childMap,
                         std::vector<TXshLevelP> &inserted,
                         const TXsheetCmdContext &ctx) {
  for (int i = 0; i < xsh->getColumnCount(); ++i) {
    TXshColumn *column = xsh->getColumn(i);
    if (!column) continue;
    TXshCellColumn *cc = column->getCellColumn();
    if (!cc) continue;

    int r0 = 0, r1 = -1;
    cc->getRange(r0, r1);
    if (cc->isEmpty() || r0 > r1) continue;

    for (int r = r0; r <= r1; ++r) {
      TXshCell cell = cc->getCell(r);
      if (cell.isEmpty() || !cell.m_level) continue;
      TXshChildLevel *srcChild = cell.m_level->getChildLevel();
      if (!srcChild) continue;

      TXshChildLevel *dstChild = 0;
      std::map<TXshChildLevel *, TXshChildLevel *>::iterator it =
          childMap.find(srcChild);
      if (it == childMap.end()) {
        dstChild           = cloneChildLevel(srcChild, ctx);
        childMap[srcChild] = dstChild;
        inserted.push_back(dstChild);
        remapNestedChildren(dstChild->getXsheet(), childMap, inserted, ctx);
      } else
        dstChild = it->second;

      cell.m_level = dstChild;
      cc->setCell(r, cell);
    }
  }
}

//-----------------------------------------------------------------------------

void collectXsheets(TXsheet *xsh, std::set<TXsheet *> &visited) {
  if (!visited.insert(xsh).second) return;

  for (int i = 0; i < xsh->getColumnCount(); ++i) {
    TXshColumn *column = xsh->getColumn(i);
    if (!column) continue;
    TXshCellColumn *cc = column->getCellColumn();
    if (!cc) continue;

    int r0 = 0, r1 = -1;
    cc->getRange(r0, r1);
    if (cc->isEmpty() || r0 > r1) continue;

    for (int r = r0; r <= r1; ++r) {
      const TXshCell cell = cc->getCell(r);
      if (cell.isEmpty() || !cell.m_level) continue;
      TXshChildLevel *child = cell.m_level->getChildLevel();
      if (child) collectXsheets(child->getXsheet(), visited);
    }
  }
}

//-----------------------------------------------------------------------------

void remapAndCloneLevels(TXsheet *xsh,
                         std::map<TXshLevel *, TXshLevelP> &levelMap,
                         std::vector<TXshLevelP> &inserted) {
  for (int i = 0; i < xsh->getColumnCount(); ++i) {
    TXshColumn *column = xsh->getColumn(i);
    if (!column) continue;
    TXshCellColumn *cc = column->getCellColumn();
    if (!cc) continue;

    int r0 = 0, r1 = -1;
    cc->getRange(r0, r1);
    if (cc->isEmpty() || r0 > r1) continue;

    for (int r = r0; r <= r1; ++r) {
      TXshCell cell = cc->getCell(r);
      if (cell.isEmpty() || !cell.m_level) continue;
      if (cell.m_level->getChildLevel()) continue;

      TXshLevel *srcLevel = cell.m_level.getPointer();
      std::map<TXshLevel *, TXshLevelP>::iterator it = levelMap.find(srcLevel);
      if (it == levelMap.end()) {
        TXshLevel *dstLevel = cloneUsedLevel(srcLevel);
        levelMap[srcLevel]  = dstLevel;
        if (dstLevel && dstLevel != srcLevel) inserted.push_back(dstLevel);
        it = levelMap.find(srcLevel);
      }

      if (it->second && it->second.getPointer() != srcLevel) {
        cell.m_level = it->second;
        cc->setCell(r, cell);
      }
    }
  }
}

//-----------------------------------------------------------------------------

void fullCloneContents(TXsheet *clonedRoot, std::vector<TXshLevelP> &inserted,
                       const TXsheetCmdContext &ctx) {
  std::map<TXshChildLevel *, TXshChildLevel *> childMap;
  remapNestedChildren(clonedRoot, childMap, inserted, ctx);

  std::set<TXsheet *> sheets;
  collectXsheets(clonedRoot, sheets);

  std::map<TXshLevel *, TXshLevelP> levelMap;
  for (TXsheet *xsh : sheets) remapAndCloneLevels(xsh, levelMap, inserted);
}

//---------------------------------------------------------------------------

//=============================================================================
// ResequenceUndo
//-----------------------------------------------------------------------------

// The cells of the column, all of one sub-xsheet, are the frames, from r0 on.
void setSubsheetFrames(TXsheet *xsh, int col, int r0,
                       const std::vector<TFrameId> &frames) {
  int first, last;
  xsh->getCellRange(col, first, last);
  if (first > last) return;
  TXshCell cell = xsh->getCell(first, col);
  assert(!cell.isEmpty() && cell.m_level->getChildLevel());
  xsh->clearCells(first, col, last - first + 1);
  for (int i = 0; i < (int)frames.size(); i++) {
    if (frames[i] == TFrameId::EMPTY_FRAME) continue;
    cell.m_frameId = frames[i];
    xsh->setCell(r0 + i, col, cell);
  }
}

//-----------------------------------------------------------------------------

class ResequenceUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  int m_col, m_r0;
  std::vector<TFrameId> m_oldFrames, m_newFrames;

  void set(const std::vector<TFrameId> &frames) const {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    setSubsheetFrames(xsh, m_col, m_r0, frames);
    m_ctx.xsheet->notifyXsheetChanged();
  }

public:
  ResequenceUndo(int col, int r0, const std::vector<TFrameId> &oldFrames,
                 const std::vector<TFrameId> &newFrames,
                 const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_col(col)
      , m_r0(r0)
      , m_oldFrames(oldFrames)
      , m_newFrames(newFrames) {}

  void undo() const override { set(m_oldFrames); }
  void redo() const override { set(m_newFrames); }

  int getSize() const override {
    return sizeof(*this) +
           (m_oldFrames.size() + m_newFrames.size()) * sizeof(TFrameId);
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Resequence :  Col%1")),
        {std::to_wstring(m_col + 1)});
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
// CloneUndo
//-----------------------------------------------------------------------------

class CloneUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshChildLevelP m_childLevel;
  int m_col;
  int m_r0;
  std::vector<TXshCell> m_cells;
  std::vector<TXshLevelP> m_clonedLevels;
  TStageObjectId m_parentId;
  bool m_withLevels;

public:
  CloneUndo(TXshChildLevel *childLevel, int col, int r0,
            const std::vector<TXshCell> &cells,
            const std::vector<TXshLevelP> &clonedLevels,
            TStageObjectId parentId, bool withLevels,
            const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_childLevel(childLevel)
      , m_col(col)
      , m_r0(r0)
      , m_cells(cells)
      , m_clonedLevels(clonedLevels)
      , m_parentId(parentId)
      , m_withLevels(withLevels) {}

  void undo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    m_ctx.xsheet->getXsheet()->removeColumn(m_col);

    if (m_withLevels) {
      auto removeIfUnused = [scene](TXshLevel *level) {
        if (level && !scene->getTopXsheet()->isLevelUsed(level))
          scene->getLevelSet()->removeLevel(level);
      };
      for (auto it = m_clonedLevels.rbegin(); it != m_clonedLevels.rend(); ++it)
        removeIfUnused(it->getPointer());
      removeIfUnused(m_childLevel.getPointer());
    }

    m_ctx.xsheet->notifyXsheetChanged();
    if (m_withLevels) m_ctx.scene->notifyCastChange();
  }

  void redo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    TXsheet *xsh      = m_ctx.xsheet->getXsheet();

    if (m_withLevels) {
      scene->getLevelSet()->insertLevel(m_childLevel.getPointer());
      for (const TXshLevelP &level : m_clonedLevels)
        scene->getLevelSet()->insertLevel(level.getPointer());
    }

    xsh->insertColumn(m_col);
    for (int i = 0; i < (int)m_cells.size(); ++i)
      if (!m_cells[i].isEmpty()) xsh->setCell(m_r0 + i, m_col, m_cells[i]);
    if (m_parentId != TStageObjectId::NoneId)
      xsh->getStageObject(TStageObjectId::ColumnId(m_col))
          ->setParent(m_parentId);

    m_ctx.xsheet->notifyXsheetChanged();
    if (m_withLevels) m_ctx.scene->notifyCastChange();
  }

  int getSize() const override {
    return sizeof(*this) + (int)(m_cells.size() * sizeof(TXshCell) +
                                 m_clonedLevels.size() * sizeof(TXshLevelP));
  }

  std::wstring getHistoryString() override {
    return withArgs(
        m_withLevels
            ? uiText("QObject",
                     QT_TRANSLATE_NOOP("QObject",
                                       "Full Clone Sub-xsheet :  Col%1"))
            : uiText("QObject",
                     QT_TRANSLATE_NOOP("QObject", "Clone Sub-xsheet :  Col%1")),
        {std::to_wstring(m_col + 1)});
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

}  // namespace

//=============================================================================

bool TSubsheetCmd::isSubsheetColumn(int col, const TXsheetCmdContext &ctx) {
  TXshColumn *column     = ctx.xsheet->getXsheet()->getColumn(col);
  TXshLevelColumn *cells = column ? column->getLevelColumn() : nullptr;
  int r0 = 0, r1 = -1;
  if (!cells || cells->getRange(r0, r1) == 0) return false;
  TXshLevel *level = cells->getCell(r0).m_level->getChildLevel();
  if (!level) return false;
  for (int r = r0 + 1; r <= r1; r++) {
    const TXshCell cell = cells->getCell(r);
    if (!cell.isEmpty() && cell.m_level.getPointer() != level) return false;
  }
  return true;
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::resequence(int col, const TXsheetCmdContext &ctx) {
  if (!isSubsheetColumn(col, ctx)) return false;
  TXsheet *xsh = ctx.xsheet->getXsheet();
  int r0, r1;
  xsh->getCellRange(col, r0, r1);
  std::vector<TFrameId> oldFrames, newFrames;
  for (int r = r0; r <= r1; r++) {
    const TXshCell cell = xsh->getCell(r, col);
    oldFrames.push_back(cell.isEmpty() ? TFrameId(TFrameId::EMPTY_FRAME)
                                       : cell.getFrameId());
  }
  const TXshCell cell  = xsh->getCell(r0, col);
  const int frameCount = cell.getChildLevel()->getXsheet()->getFrameCount();
  for (int i = 0; i < std::max(frameCount, 1); i++)
    newFrames.push_back(TFrameId(i + 1));

  TUndoManager::manager()->add(
      new ResequenceUndo(col, r0, oldFrames, newFrames, ctx));
  setSubsheetFrames(xsh, col, r0, newFrames);
  xsh->updateFrameCount();

  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  return true;
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::clone(int col, bool withLevels,
                         const TXsheetCmdContext &ctx) {
  if (!isSubsheetColumn(col, ctx)) return false;

  TXsheet *xsh = ctx.xsheet->getXsheet();
  int r0, r1;
  xsh->getCellRange(col, r0, r1);
  const TXshCell first = xsh->getCell(r0, col);
  TXsheet *childXsh    = first.getChildLevel()->getXsheet();

  const int newCol = col + 1;
  xsh->insertColumn(newCol);
  TXshChildLevel *newLevel =
      ctx.scene->getScene()->getChildStack()->createChild(0, newCol);
  TXsheet *newChildXsh = newLevel->getXsheet();
  // the cell that createChild() made; ours keep the level from here on
  TXshChildLevelP keep(newLevel);

  std::vector<TXshLevelP> clonedLevels;
  copySheet(childXsh, newChildXsh, ctx, [&]() {
    if (withLevels) fullCloneContents(newChildXsh, clonedLevels, ctx);
  });
  newChildXsh->updateFrameCount();

  xsh->removeCells(0, newCol);
  // the cells show the same frames as the copied ones
  std::vector<TXshCell> cells;
  for (int r = r0; r <= r1; r++) {
    TXshCell cell = xsh->getCell(r, col);
    if (cell.isEmpty())
      cell = TXshCell();
    else {
      cell.m_level = newLevel;
      xsh->setCell(r, newCol, cell);
    }
    cells.push_back(cell);
  }

  const TStageObjectId parentId =
      xsh->getStageObjectParent(TStageObjectId::ColumnId(col));
  xsh->getStageObject(TStageObjectId::ColumnId(newCol))->setParent(parentId);

  xsh->updateFrameCount();
  TUndoManager::manager()->add(new CloneUndo(
      newLevel, newCol, r0, cells, clonedLevels, parentId, withLevels, ctx));

  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  if (withLevels) ctx.scene->notifyCastChange();
  return true;
}
