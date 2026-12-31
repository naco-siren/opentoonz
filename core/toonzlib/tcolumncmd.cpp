

#include "toonz/tcolumncmd.h"

// TnzLib includes
#include "toonz/fxdag.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/preferences.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheetexpr.h"
#include "toonz/txshzeraryfxcolumn.h"

// TnzExt includes
#include "ext/plasticskeletondeformation.h"

// TnzBase includes
#include "tdoublekeyframe.h"
#include "tdoubleparam.h"
#include "texpression.h"
#include "tfx.h"
#include "tmacrofx.h"
#include "tparamcontainer.h"
#include "tparamset.h"

// TnzCore includes
#include "tconvert.h"
#include "tw/stringtable.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <list>
#include <map>
#include <memory>

namespace {

typedef std::map<TFxPort *, TFx *> FxLinks;
typedef std::map<TStageObjectId, TStageObjectId> ObjParents;
typedef std::map<TStageObjectId, std::vector<TStageObjectId>> ObjChildren;

//-----------------------------------------------------------------------------

bool canRemoveFx(const std::set<TFx *> &leaves, TFx *fx) {
  bool removeFx = false;
  for (int i = 0; i < fx->getInputPortCount(); i++) {
    TFx *inputFx = fx->getInputPort(i)->getFx();
    if (!inputFx) continue;
    if (leaves.count(inputFx) > 0) {
      removeFx = true;
      continue;
    }
    if (!canRemoveFx(leaves, inputFx)) return false;
    removeFx = true;
  }
  return removeFx;
}

//-----------------------------------------------------------------------------

// Whether one of the columns was of sound.
bool removeColumnsAndFxs(const TXsheetCmdContext &ctx, std::set<int> &indices,
                         bool onlyColumns) {
  TXsheet *xsh = ctx.xsheet->getXsheet();

  // the camera column can not be deleted
  indices.erase(-1);

  // look for the fxs to delete: first the columns' own
  std::set<TFx *> leaves;
  for (int index : indices) {
    if (index < 0) continue;
    TXshColumn *column = xsh->getColumn(index);
    if (!column) continue;
    TFx *fx = column->getFx();
    if (fx) leaves.insert(fx);
  }

  // then the ones that can go along with them
  std::vector<TFx *> fxsToKill = TColumnCmd::getFxsOfColumns(xsh, leaves);

  bool soundColumnRemoved = false;
  for (auto it = indices.rbegin(); it != indices.rend(); ++it) {
    TXshColumn *column = xsh->getColumn(*it);
    if (column && column->getSoundColumn()) soundColumnRemoved = true;
    if (column && column->getFx()) ctx.fx->setFx(0);
    xsh->removeColumn(*it);
  }

  TFxSet *fxSet = xsh->getFxDag()->getInternalFxs();
  for (int i = 0; i < (int)fxsToKill.size() && !onlyColumns; i++) {
    TFx *fx = fxsToKill[i];

    if (fx == ctx.fx->getFx()) ctx.fx->setFx(0);
    if (fx->getLinkedFx() != fx) fx->unlinkParams();

    for (int j = fx->getOutputConnectionCount() - 1; j >= 0; j--) {
      TFxPort *port = fx->getOutputConnection(j);

      TFx *outFx = port->getOwnerFx();
      if (TZeraryFx *zeraryFx = dynamic_cast<TZeraryFx *>(outFx))
        outFx = zeraryFx->getColumnFx();

      if (std::find(fxsToKill.begin(), fxsToKill.end(), outFx) ==
              fxsToKill.end() &&
          leaves.count(outFx) == 0)
        port->setFx(0);
    }

    fxSet->removeFx(fx);
    xsh->getFxDag()->getTerminalFxs()->removeFx(fx);
  }

  xsh->updateFrameCount();
  indices.clear();
  return soundColumnRemoved;
}

//-----------------------------------------------------------------------------

void deleteColumnsWithoutUndo(const TXsheetCmdContext &ctx,
                              std::set<int> &indices,
                              bool onlyColumns = false) {
  const bool soundColumnRemoved =
      removeColumnsAndFxs(ctx, indices, onlyColumns);

  ctx.xsheet->notifyXsheetChanged();
  ctx.object->notifyObjectIdSwitched();
  if (soundColumnRemoved) {
    ctx.scene->notifyCastChange();
    ctx.xsheet->notifyXsheetSoundChanged();
  }
}

//-----------------------------------------------------------------------------

void resetColumns(const TXsheetCmdContext &ctx,
                  const StageObjectsDataCore &data, std::set<int> indices,
                  const FxLinks &columnFxLinks,
                  const ObjParents &columnObjParents = ObjParents(),
                  const ObjChildren &columnObjChildren = ObjChildren()) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::list<int> restoredSplineIds;
  data.restoreObjects(indices, restoredSplineIds, xsh, 0);
  for (const auto &link : columnFxLinks) link.first->setFx(link.second);

  // connect the stage objects as they were
  for (const auto &parent : columnObjParents) {
    TStageObject *obj = xsh->getStageObject(parent.first);
    if (obj) obj->setParent(parent.second);
  }

  for (const auto &children : columnObjChildren)
    for (const TStageObjectId &childId : children.second) {
      TStageObject *child = xsh->getStageObject(childId);
      if (child) child->setParent(children.first);
    }

  ctx.xsheet->notifyXsheetChanged();
  ctx.object->notifyObjectIdSwitched();
}

//-----------------------------------------------------------------------------

// "Col1, Col4"
template <typename Iterator, typename Index>
std::wstring columnNames(Iterator begin, Iterator end, Index index) {
  std::wstring str;
  for (Iterator it = begin; it != end; ++it) {
    if (it != begin) str += L", ";
    str += L"Col" + std::to_wstring(index(*it) + 1);
  }
  return str;
}

std::wstring columnNames(const std::set<int> &indices) {
  return columnNames(indices.begin(), indices.end(), [](int i) { return i; });
}

//=============================================================================
//  PasteColumnsUndo
//-----------------------------------------------------------------------------

class PasteColumnsUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::set<int> m_indices;
  StageObjectsDataCore m_data;
  FxLinks m_columnLinks;
  std::wstring m_historyText;

public:
  PasteColumnsUndo(const std::set<int> &indices, const TXsheetCmdContext &ctx,
                   const std::wstring &historyText)
      : m_ctx(ctx), m_indices(indices), m_historyText(historyText) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    m_data.storeColumns(indices, xsh, 0);
    m_data.storeColumnFxs(indices, xsh, 0);
    for (int index : m_indices) {
      TXshColumn *column = xsh->getColumn(index);
      if (!column || !column->getFx()) continue;
      TFx *fx = column->getFx();
      for (int i = 0; i < fx->getOutputConnectionCount(); i++)
        m_columnLinks[fx->getOutputConnection(i)] = fx;
    }
  }

  void undo() const override {
    std::set<int> indices = m_indices;
    deleteColumnsWithoutUndo(m_ctx, indices);
  }

  void redo() const override {
    resetColumns(m_ctx, m_data, m_indices, m_columnLinks);
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    if (!m_historyText.empty()) return m_historyText;
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Paste Column :  ")) +
           columnNames(m_indices);
  }

  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
//  DeleteColumnsUndo
//-----------------------------------------------------------------------------

class DeleteColumnsUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::set<int> m_indices;

  FxLinks m_columnFxLinks;
  ObjChildren m_columnObjChildren;
  ObjParents m_columnObjParents;

  mutable std::unique_ptr<StageObjectsDataCore> m_data;
  bool m_onlyColumns;

public:
  DeleteColumnsUndo(const std::set<int> &indices, const TXsheetCmdContext &ctx,
                    bool onlyColumns)
      : m_ctx(ctx)
      , m_indices(indices)
      , m_data(new StageObjectsDataCore)
      , m_onlyColumns(onlyColumns) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    m_data->storeColumns(m_indices, xsh, 0);
    m_data->storeColumnFxs(m_indices, xsh, 0);

    for (int index : m_indices) {
      TXshColumn *column = xsh->getColumn(index);
      if (!column) continue;

      // Store output links
      if (TFx *fx = column->getFx()) {
        for (int i = 0; i < fx->getOutputConnectionCount(); ++i) {
          // Only links whose output-connected fx is in the xsheet (ie not
          // temporary) are stored. Temporaries may be erased without an undo
          // notification...
          TFx *outFx = fx->getOutputConnection(i)->getOwnerFx();
          if (xsh->getFxDag()->getInternalFxs()->containsFx(outFx))
            m_columnFxLinks[fx->getOutputConnection(i)] = fx;
        }
      }

      // Store TStageObject children
      int pegbarsCount     = xsh->getStageObjectTree()->getStageObjectCount();
      TStageObjectId id    = TStageObjectId::ColumnId(index);
      TStageObject *pegbar = xsh->getStageObject(id);
      for (int i = 0; i < pegbarsCount; ++i) {
        TStageObject *other = xsh->getStageObjectTree()->getStageObject(i);
        if (other == pegbar) continue;

        if (other->getParent() == id)
          m_columnObjChildren[id].push_back(other->getId());
      }

      // and the parent
      m_columnObjParents[id] = pegbar->getParent();
    }
  }

  void redo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    assert(!m_data.get());
    m_data.reset(new StageObjectsDataCore);

    m_data->storeColumns(m_indices, xsh, 0);
    m_data->storeColumnFxs(m_indices, xsh, 0);

    std::set<int> indices = m_indices;
    deleteColumnsWithoutUndo(m_ctx, indices, m_onlyColumns);
  }

  void undo() const override {
    resetColumns(m_ctx, *m_data, m_indices, m_columnFxLinks, m_columnObjParents,
                 m_columnObjChildren);

    m_data.reset();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Delete Column :  ")) +
           columnNames(m_indices);
  }

  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
//  MoveColumnsUndo
//-----------------------------------------------------------------------------

class MoveColumnsUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::set<int> m_indices;  // after the move
  int m_delta;

public:
  MoveColumnsUndo(const std::set<int> &indices, int delta,
                  const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_indices(indices), m_delta(delta) {
    assert(delta != 0);
    assert(!indices.empty());
    assert(*indices.begin() >= 0);
    assert(delta < 0 || *indices.begin() - delta >= 0);
  }

  void undo() const override {
    TColumnCmd::moveColumnsWithoutUndo(m_indices, -m_delta, m_ctx);
    notify(before());
  }

  void redo() const override {
    TColumnCmd::moveColumnsWithoutUndo(before(), m_delta, m_ctx);
    notify(m_indices);
  }

  int getSize() const override {
    return sizeof(*this) + m_indices.size() * sizeof(int);
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Move Columns"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }

private:
  std::set<int> before() const {
    std::set<int> indices;
    for (int index : m_indices) indices.insert(index - m_delta);
    return indices;
  }

  // The columns are selected where they are now (known issue 156: the
  // selection was dropped)
  void notify(const std::set<int> &selected) const {
    if (m_ctx.selectColumns)
      m_ctx.selectColumns(selected);
    else if (m_ctx.dropSelection)
      m_ctx.dropSelection();
    m_ctx.xsheet->notifyXsheetChanged();
  }
};

//=============================================================================
//  InsertEmptyColumnsUndo
//-----------------------------------------------------------------------------

class InsertEmptyColumnsUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::vector<std::pair<int, int>> m_columnBlocks;  // where, how many

public:
  InsertEmptyColumnsUndo(const std::vector<int> &indices,
                         const TXsheetCmdContext &ctx, bool insertAfter)
      : m_ctx(ctx) {
    std::vector<int>::const_iterator cb, ce, cEnd = indices.end();

    for (cb = indices.begin(); cb != cEnd;
         cb = ce)  // As long as block end is ok
    {
      int c = *cb;  // Find a corresponding block start
      for (ce = cb, ++ce, ++c;
           (ce != cEnd) && (*ce == c);)  // by iterating as long as the next
        ++ce, ++c;  // column index is the previous one + 1

      int insertAt = (insertAfter ? c : *cb);
      m_columnBlocks.push_back(std::make_pair(insertAt, c - *cb));
    }

    assert(!m_columnBlocks.empty());
  }

  void redo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    // If this is the very first column, add one now since there is always
    // 1 visible on the screen but its not actually there yet.
    if (!xsh->getColumnCount()) xsh->insertColumn(0);

    for (auto bt = m_columnBlocks.rbegin(); bt != m_columnBlocks.rend(); ++bt)
      for (int n = 0; n != bt->second; ++n) xsh->insertColumn(bt->first);

    notify();
  }

  void undo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    for (const auto &block : m_columnBlocks)
      for (int n = 0; n != block.second; ++n) xsh->removeColumn(block.first);

    notify();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Insert Column :  ")) +
           columnNames(m_columnBlocks.begin(), m_columnBlocks.end(),
                       [](const std::pair<int, int> &b) { return b.first; });
  }

  int getHistoryType() override { return HistoryType::Xsheet; }

private:
  void notify() const {
    m_ctx.scene->setDirtyFlag(true);
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.object->notifyObjectIdSwitched();
  }
};

}  // namespace

//=============================================================================

std::vector<TFx *> TColumnCmd::getFxsOfColumns(
    TXsheet *xsh, const std::set<TFx *> &columnFxs) {
  std::vector<TFx *> fxs;
  TFxSet *fxSet = xsh->getFxDag()->getInternalFxs();
  for (int i = 0; i < fxSet->getFxCount(); i++) {
    TFx *fx = fxSet->getFx(i);
    if (canRemoveFx(columnFxs, fx)) fxs.push_back(fx);
  }
  return fxs;
}

//-----------------------------------------------------------------------------

namespace {

// Those that the function editor shows, by the names it has for them
// (FunctionTreeModel::refreshData(), Channel::getLongName())
class ParamsOfSheet {
public:
  struct Entry {
    TDoubleParam *param;
    std::wstring name;
    bool isDeleted;
  };
  std::vector<Entry> all;

  void add(TStageObject *object, bool isDeleted) {
    const std::wstring group = ::to_wstring(object->getFullName());
    for (int c = 0; c < TStageObject::T_ChannelCount; ++c)
      add(object->getParam(TStageObject::Channel(c)), group, "", isDeleted);
    const PlasticSkeletonDeformationP &plastic =
        object->getPlasticSkeletonDeformation();
    if (!plastic) return;
    add(plastic->skeletonIdsParam().getPointer(), group, "", isDeleted);
    PlasticSkeletonDeformation::vd_iterator v, end;
    for (plastic->vertexDeformations(v, end); v != end; ++v)
      for (const TDoubleParamP &param : (*v).second->m_params)
        add(param.getPointer(), *(*v).first, "", isDeleted);
  }
  void add(TFx *fx, bool isDeleted) {
    std::vector<TFx *> parts;
    if (TMacroFx *macro = dynamic_cast<TMacroFx *>(fx))
      for (const TFxP &part : macro->getFxs())
        parts.push_back(part.getPointer());
    else
      parts.push_back(fx);
    for (TFx *part : parts) {
      const TParamContainer *params = part->getParams();
      for (int i = 0; i < params->getParamCount(); ++i) {
        if (params->isParamHidden(i)) continue;
        TParam *param = params->getParam(i);
        if (TDoubleParam *number = dynamic_cast<TDoubleParam *>(param))
          add(number, fx->getFxId(), part->getFxType() + ".", isDeleted);
        else if (TParamSet *set = dynamic_cast<TParamSet *>(param))
          for (int k = 0; k < set->getParamCount(); ++k)
            add(dynamic_cast<TDoubleParam *>(set->getParam(k).getPointer()),
                fx->getFxId(), "", isDeleted);
      }
    }
  }

private:
  void add(TDoubleParam *param, const std::wstring &group,
           const std::string &prefix, bool isDeleted) {
    if (!param) return;
    const std::wstring name =
        param->hasUILabel()
            ? ::to_wstring(param->getUILabel())
            : TStringTable::translate(prefix + param->getName());
    all.push_back({param, group + L" " + name, isDeleted});
  }
};

// Those whose expressions name what is deleted, or if none of that, one of the
// columns that get another number
std::vector<std::wstring> expressionsThatBreak(const std::set<int> &indices,
                                               const std::set<int> &renumbered,
                                               bool isShift, TXsheet *xsh,
                                               bool onlyColumns) {
  // what is deleted (removeColumnsAndFxs())
  std::set<int> columns;
  std::set<TFx *> columnFxs, fxs;
  for (int index : indices) {
    TXshColumn *column = index < 0 ? nullptr : xsh->getColumn(index);
    if (!column) continue;
    columns.insert(index);
    if (TFx *fx = column->getFx()) columnFxs.insert(fx);
    if (TXshZeraryFxColumn *zerary = column->getZeraryFxColumn())
      fxs.insert(zerary->getZeraryColumnFx()->getZeraryFx());
  }
  if (!onlyColumns)
    for (TFx *fx : TColumnCmd::getFxsOfColumns(xsh, columnFxs)) fxs.insert(fx);

  ParamsOfSheet params;
  TStageObjectTree *objects = xsh->getStageObjectTree();
  for (int i = 0; i < objects->getStageObjectCount(); ++i) {
    TStageObject *object    = objects->getStageObject(i);
    const TStageObjectId id = object->getId();
    if (id.isColumn() && xsh->isColumnEmpty(id.getIndex())) continue;
    params.add(object, id.isColumn() && columns.count(id.getIndex()));
  }
  std::vector<TFx *> all;
  xsh->getFxDag()->getFxs(all);
  for (int i = 0; i < xsh->getColumnCount(); ++i)
    if (TXshColumn *column = xsh->getColumn(i))
      if (TXshZeraryFxColumn *zerary = column->getZeraryFxColumn())
        all.push_back(zerary->getZeraryColumnFx()->getZeraryFx());
  for (TFx *fx : all)
    if (fx) params.add(fx, fxs.count(fx) > 0);

  std::set<TDoubleParam *> deleted;
  for (const ParamsOfSheet::Entry &entry : params.all)
    if (entry.isDeleted) deleted.insert(entry.param);

  const auto isNamed = [&](TDoubleParam *param) {
    bool isLost = false, isShifted = false;
    for (int k = 0; k < param->getKeyframeCount(); ++k) {
      const TDoubleKeyframe &key = param->getKeyframe(k);
      if (key.m_type != TDoubleKeyframe::Expression &&
          key.m_type != TDoubleKeyframe::SimilarShape)
        continue;
      TExpression expression;
      expression.setGrammar(param->getGrammar());
      expression.setText(key.m_expressionText);
      std::set<int> itsColumns;
      std::set<TDoubleParam *> itsParams;
      referenceParams(expression, itsColumns, itsParams);
      for (int column : itsColumns) {
        isLost    = isLost || columns.count(column);
        isShifted = isShifted || renumbered.count(column);
      }
      for (TDoubleParam *other : itsParams)
        isLost = isLost || deleted.count(other);
    }
    return isShift ? isShifted && !isLost : isLost;
  };
  std::vector<std::wstring> names;
  for (const ParamsOfSheet::Entry &entry : params.all)
    if (!deleted.count(entry.param) && isNamed(entry.param))
      names.push_back(entry.name);
  return names;
}

}  // namespace

std::vector<std::wstring> TColumnCmd::expressionsThatName(
    const std::set<int> &indices, TXsheet *xsh, bool onlyColumns) {
  return expressionsThatBreak(indices, {}, false, xsh, onlyColumns);
}

std::vector<std::wstring> TColumnCmd::expressionsThatShift(
    const std::set<int> &renumbered, const std::set<int> &deleted,
    TXsheet *xsh) {
  if (renumbered.empty()) return {};
  return expressionsThatBreak(deleted, renumbered, true, xsh, false);
}

//-----------------------------------------------------------------------------

void TColumnCmd::insertEmptyColumns(const std::set<int> &indices,
                                    const TXsheetCmdContext &ctx,
                                    bool insertAfter) {
  if (indices.empty()) return;
  // Filter out all less than 0 indices (in particular, the 'camera' column
  // in the Toonz derivative product "Tab")
  std::vector<int> positiveIndices(indices.begin(), indices.end());
  if (positiveIndices[0] < 0) {
    if (!insertAfter) return;
    // If inserting after on camera column, change it to insert before on column
    // 1
    positiveIndices[0] = 0;
    insertAfter        = false;
  }

  TUndo *undo = new InsertEmptyColumnsUndo(positiveIndices, ctx, insertAfter);
  undo->redo();
  TUndoManager::manager()->add(undo);
}

//-----------------------------------------------------------------------------

void TColumnCmd::deleteColumns(std::set<int> &indices,
                               const TXsheetCmdContext &ctx, bool onlyColumns,
                               bool withoutUndo) {
  indices.erase(-1);  // Ignore camera column
  if (indices.empty()) return;

  if (!withoutUndo)
    TUndoManager::manager()->add(
        new DeleteColumnsUndo(indices, ctx, onlyColumns));

  deleteColumnsWithoutUndo(ctx, indices, onlyColumns);
  ctx.scene->setDirtyFlag(true);
}

//-----------------------------------------------------------------------------

void TColumnCmd::removeColumns(std::set<int> &indices,
                               const TXsheetCmdContext &ctx, bool onlyColumns) {
  indices.erase(-1);
  if (indices.empty()) return;
  if (removeColumnsAndFxs(ctx, indices, onlyColumns))
    ctx.scene->notifyCastChange();
  ctx.scene->setDirtyFlag(true);
}

//-----------------------------------------------------------------------------

TCmdResult TColumnCmd::pasteColumns(std::set<int> &indices,
                                    const StageObjectsDataCore &data,
                                    const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  if (data.checkCircularReferences(xsh))
    return TCmdResult::failed(uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject",
                          "It is not possible to paste the columns: there is a "
                          "circular reference.")));

  std::list<int> restoredSplineIds;
  data.restoreObjects(indices, restoredSplineIds, xsh,
                      StageObjectsDataCore::eDoClone, TConst::nowhere);
  ctx.xsheet->notifyXsheetChanged();
  ctx.object->notifyObjectIdSwitched();

  TUndoScopedBlock undoBlock;
  addPasteColumnsUndo(indices, ctx);
  ctx.scene->setDirtyFlag(true);

  // make sure that the levels contained in the pasted columns are registered
  // in the scene cast it may rename the level if there is another level with
  // the same name
  std::set<TXshLevel *> levels;
  for (int index : indices)
    TLevelCmd::getUsedLevels(xsh->getColumn(index), levels);
  TLevelCmd::addMissingLevelsToCast(levels, ctx);
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

void TColumnCmd::addPasteColumnsUndo(const std::set<int> &indices,
                                     const TXsheetCmdContext &ctx,
                                     const std::wstring &historyText) {
  TUndoManager::manager()->add(new PasteColumnsUndo(indices, ctx, historyText));
}

//-----------------------------------------------------------------------------

void TColumnCmd::moveColumnsWithoutUndo(const std::set<int> &indices, int delta,
                                        const TXsheetCmdContext &ctx) {
  if (indices.empty()) return;
  if (delta < 0 && *indices.begin() + delta < 0) delta = -*indices.begin();
  if (delta == 0) return;

  TXsheet *xsh = ctx.xsheet->getXsheet();
  if (delta > 0)
    for (auto it = indices.rbegin(); it != indices.rend(); ++it)
      xsh->moveColumn(*it, *it + delta);
  else
    for (int index : indices) xsh->moveColumn(index, index + delta);

  int col = ctx.column->getColumnIndex();
  if (indices.count(col) > 0) ctx.column->setColumnIndex(col + delta);
}

//-----------------------------------------------------------------------------

void TColumnCmd::addMoveColumnsUndo(const std::set<int> &indices, int delta,
                                    const TXsheetCmdContext &ctx) {
  TUndoManager::manager()->add(new MoveColumnsUndo(indices, delta, ctx));
  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
}

//-----------------------------------------------------------------------------

void TColumnCmd::moveColumns(const std::set<int> &indices, int delta,
                             const TXsheetCmdContext &ctx) {
  if (indices.empty() || *indices.begin() < 0) return;
  delta = std::max(delta, -*indices.begin());
  if (delta == 0) return;

  moveColumnsWithoutUndo(indices, delta, ctx);
  std::set<int> moved;
  for (int index : indices) moved.insert(index + delta);
  addMoveColumnsUndo(moved, delta, ctx);
}

//-----------------------------------------------------------------------------

bool TColumnCmd::switchColumns(Switch what, SwitchTo to, SwitchTarget target,
                               const std::set<int> &selected,
                               const TXsheetCmdContext &ctx) {
  TXsheet *xsh      = ctx.xsheet->getXsheet();
  Preferences *pref = Preferences::instance();
  int current       = ctx.column->getColumnIndex();
  bool switched = false, soundChanged = false;

  for (int i = pref->isXsheetCameraColumnVisible() ? -1 : 0;
       i < xsh->getColumnCount(); i++) {
    if (i >= 0 && xsh->isColumnEmpty(i)) continue;
    TXshColumn *column = xsh->getColumn(i);
    if (!column) continue;
    if (target == SwitchTarget::Selected && selected.count(i) == 0) continue;
    if (target == SwitchTarget::Upper && i < current) continue;

    bool negate = (target == SwitchTarget::Current && i != current) ||
                  (target == SwitchTarget::Upper && i == current);
    auto state = [&](bool on) {
      return to == SwitchTo::Opposite ? !on : (to == SwitchTo::On) != negate;
    };

    switch (what) {
    case Switch::Lock:
      column->lock(state(column->isLocked()));
      break;
    case Switch::Preview:
      column->setPreviewVisible(state(column->isPreviewVisible()));
      // sync camstand visibility
      if (pref->isUnifyColumnVisibilityTogglesEnabled())
        column->setCamstandVisible(column->isPreviewVisible());
      break;
    case Switch::Camstand:
      column->setCamstandVisible(state(column->isCamstandVisible()));
      if (column->getSoundColumn()) soundChanged = true;
      break;
    }
    switched = true;
  }

  if (soundChanged) ctx.xsheet->notifyXsheetSoundChanged();
  ctx.xsheet->notifyXsheetChanged();
  ctx.scene->setDirtyFlag(true);
  return switched;
}
