

#include "toonz/tsubsheetcmd.h"

// TnzLib includes
#include "toonz/celldatacore.h"
#include "toonz/childstack.h"
#include "toonz/fxdag.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"

// TnzExt includes
#include "ext/plasticskeletondeformation.h"

// TnzBase includes
#include "tdoubleparam.h"
#include "tfx.h"
#include "tfxattributes.h"
#include "tparamcontainer.h"
#include "tparamset.h"

// TnzCore includes
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <list>
#include <map>
#include <memory>

namespace {

template <typename T, typename V>
bool contains(const std::vector<T> &list, const V &value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

template <typename K, typename T, typename V>
bool contains(const std::map<K, T> &map, const V &key) {
  return map.count(key) > 0;
}

//-----------------------------------------------------------------------------

struct GroupData {
public:
  std::vector<int> m_groupIds;
  std::vector<std::wstring> m_groupNames;
  int m_editingGroup;

  GroupData(const std::vector<int> &groupIds,
            const std::vector<std::wstring> &groupNames, int editingGroup)
      : m_groupIds(groupIds)
      , m_groupNames(groupNames)
      , m_editingGroup(editingGroup) {}
};

//-----------------------------------------------------------------------------

// Zerary fxs and zerary COLUMN fxs are separate, and fx port connections
// are stored in the actual zerary fx.
TFx *getActualFx(TFx *fx) {
  TZeraryColumnFx *zeraryColumnFx = dynamic_cast<TZeraryColumnFx *>(fx);
  return zeraryColumnFx ? zeraryColumnFx->getZeraryFx() : fx;
}

//-----------------------------------------------------------------------------

void setFxParamToCurrentScene(TFx *fx, TXsheet *xsh) {
  for (int i = 0; i < fx->getParams()->getParamCount(); i++) {
    TParam *param = fx->getParams()->getParam(i);
    if (TDoubleParam *dp = dynamic_cast<TDoubleParam *>(param))
      xsh->getStageObjectTree()->setGrammar(dp);
    else if (dynamic_cast<TPointParam *>(param) ||
             dynamic_cast<TRangeParam *>(param) ||
             dynamic_cast<TPixelParam *>(param)) {
      TParamSet *paramSet = dynamic_cast<TParamSet *>(param);
      assert(paramSet);
      int f;
      for (f = 0; f < paramSet->getParamCount(); f++) {
        TDoubleParam *dp =
            dynamic_cast<TDoubleParam *>(paramSet->getParam(f).getPointer());
        if (!dp) continue;
        xsh->getStageObjectTree()->setGrammar(dp);
      }
    }
  }
}

//-----------------------------------------------------------------------------

std::vector<TStageObjectId> getRoots(const std::vector<TStageObjectId> &objIds,
                                     TXsheet *xsh) {
  std::vector<TStageObjectId> roots;
  std::map<TStageObjectId, std::string> parentHandles;
  TStageObjectTree *pegTree = xsh->getStageObjectTree();
  for (int i = 0; i < objIds.size(); i++) {
    TStageObject *obj       = pegTree->getStageObject(objIds.at(i), false);
    TStageObjectId parentId = obj->getParent();
    bool parentIsColumn = parentId.isColumn() && !contains(objIds, parentId);
    std::string parentHandle = obj->getParentHandle();
    if (!parentIsColumn && !contains(objIds, parentId) &&
        (parentHandles.count(parentId) == 0 ||
         parentHandles[parentId] != parentHandle)) {
      parentHandles[parentId] = parentHandle;
      roots.push_back(parentId);
    }
  }
  return roots;
}

//-----------------------------------------------------------------------------

std::map<TFx *, std::vector<TFxPort *>> isConnected(
    const std::set<int> &indices, const std::set<TFx *> &internalFxs,
    TXsheet *xsh) {
  std::set<int>::const_iterator it;
  std::map<TFx *, std::vector<TFxPort *>> roots;
  for (it = indices.begin(); it != indices.end(); it++) {
    TFx *fx = xsh->getColumn(*it)->getFx();
    if (!fx) continue;
    int i, outputCount = fx->getOutputConnectionCount();
    for (i = 0; i < outputCount; i++) {
      TFx *outFx = fx->getOutputConnection(i)->getOwnerFx();
      if (internalFxs.find(outFx) == internalFxs.end())
        roots[fx].push_back(fx->getOutputConnection(i));
    }
  }
  std::set<TFx *>::const_iterator it2;
  for (it2 = internalFxs.begin(); it2 != internalFxs.end(); it2++) {
    int i, outputCount = (*it2)->getOutputConnectionCount();
    for (i = 0; i < outputCount; i++) {
      TFx *outFx = (*it2)->getOutputConnection(i)->getOwnerFx();
      if (internalFxs.find(outFx) == internalFxs.end())
        roots[*it2].push_back((*it2)->getOutputConnection(i));
    }
  }
  return roots;
}

//-----------------------------------------------------------------------------

// returns true if the column indexed with col contains only the childLevel.
// if not, false is returned and in from and to is put the frame range contained
// the frame indexed with row.
bool mustRemoveColumn(int &from, int &to, TXshChildLevel *childLevel,
                      TXsheet *xsh, int col, int row) {
  bool removeColumn = true;
  bool rangeFound   = false;
  from              = -1;
  to                = -1;
  int i, r0, r1;
  xsh->getColumn(col)->getRange(r0, r1);
  for (i = r0; i <= r1; i++) {
    TXshCell cell       = xsh->getCell(i, col);
    TXshChildLevel *app = cell.getChildLevel();
    if (app != childLevel) {
      removeColumn = false;
      if (from != -1 && to != -1) {
        rangeFound = from <= row && row <= to;
        if (!rangeFound) from = to = -1;
      }
      continue;
    }
    if (from == -1 && !rangeFound) {
      from = to = i;
    } else if (from != -1 && !rangeFound) {
      to = i;
    }
  }
  return removeColumn;
}

//-----------------------------------------------------------------------------

class FxConnections {
  bool m_isTerminal;
  std::map<int, TFx *> m_inputLinks;
  std::map<TFx *, int> m_outputLinks;
  std::vector<TFx *> m_notTerminalInputFxs;

public:
  FxConnections() {}
  ~FxConnections() {}

  void setIsTerminal(bool isTerminal) { m_isTerminal = isTerminal; }
  void setInputLink(int portIndex, TFx *inputFx) {
    m_inputLinks[portIndex] = inputFx;
  }
  void setOutputLink(TFx *outputFx, int portIndex) {
    m_outputLinks[outputFx] = portIndex;
  }
  void addNotTerminalInputFx(TFx *fx) { m_notTerminalInputFxs.push_back(fx); }
  std::map<int, TFx *> getInputLinks() { return m_inputLinks; }
  std::map<TFx *, int> getOutputLinks() { return m_outputLinks; }
  std::vector<TFx *> getNotTerminalInputFxs() { return m_notTerminalInputFxs; }
  bool isTerminal() { return m_isTerminal; }
};

//-----------------------------------------------------------------------------

void getFxConnections(std::map<TFx *, FxConnections> &fxConnetcions,
                      const std::set<TFx *> &fxs, TXsheet *xsh) {
  TFxSet *terminalFxs = xsh->getFxDag()->getTerminalFxs();
  for (auto const &fx : fxs) {
    FxConnections connections;
    connections.setIsTerminal(terminalFxs->containsFx(fx));
    int i;
    for (i = 0; i < fx->getInputPortCount(); i++) {
      TFx *inputFx = fx->getInputPort(i)->getFx();
      connections.setInputLink(i, inputFx);
      if (connections.isTerminal()) connections.addNotTerminalInputFx(inputFx);
    }
    for (i = 0; i < fx->getOutputConnectionCount(); i++) {
      TFx *outputFx = fx->getOutputConnection(i)->getOwnerFx();
      int j, inputCount = outputFx->getInputPortCount();
      if (inputCount == 0) continue;
      for (j = 0; j < inputCount; j++) {
        TFx *inputFx = outputFx->getInputPort(j)->getFx();
        if (inputFx == fx) break;
      }
      connections.setOutputLink(outputFx, j);
    }
    fxConnetcions[fx] = connections;
  }
}

//-----------------------------------------------------------------------------

void getColumnOutputConnections(
    TXsheet *xsh, const std::set<int> &indices,
    std::map<TFx *, std::vector<TFxPort *>> &columnOutputConnections) {
  std::set<int>::const_iterator it;
  for (it = indices.begin(); it != indices.end(); it++) {
    int i              = *it;
    TXshColumn *column = xsh->getColumn(i);
    if (!column) continue;
    TFx *columnFx = column->getFx();
    if (!columnFx) continue;
    std::vector<TFxPort *> ports;
    int j;
    for (j = 0; j < columnFx->getOutputConnectionCount(); j++)
      ports.push_back(columnFx->getOutputConnection(j));
    columnOutputConnections[columnFx] = ports;
  }
}

//-----------------------------------------------------------------------------

void getChildren(
    TXsheet *xsh, const std::set<int> &indices,
    std::map<TStageObjectId, std::vector<TStageObjectId>> &children) {
  std::set<int>::const_iterator it;
  for (it = indices.begin(); it != indices.end(); it++) {
    TStageObjectId id = TStageObjectId::ColumnId(*it);
    TStageObject *obj = xsh->getStageObjectTree()->getStageObject(id, false);
    assert(obj);
    if (obj && !obj->getChildren().empty()) {
      std::list<TStageObject *> childrenObj = obj->getChildren();
      std::list<TStageObject *>::iterator it2;
      for (it2 = childrenObj.begin(); it2 != childrenObj.end(); it2++) {
        TStageObjectId childId = (*it2)->getId();
        children[id].push_back(childId);
      }
    }
  }
}

//-----------------------------------------------------------------------------

void getParents(TXsheet *xsh, const std::set<int> &indices,
                std::map<TStageObjectId, TStageObjectId> &parents) {
  std::set<int>::const_iterator it;
  for (it = indices.begin(); it != indices.end(); it++) {
    TStageObjectId id = TStageObjectId::ColumnId(*it);
    TStageObject *obj = xsh->getStageObjectTree()->getStageObject(id, false);
    assert(obj);
    if (obj) parents[id] = obj->getParent();
  }
}

//-----------------------------------------------------------------------------

void setColumnOutputConnections(
    const std::map<TFx *, std::vector<TFxPort *>> &columnOutputConnections) {
  std::map<TFx *, std::vector<TFxPort *>>::const_iterator it;
  for (it = columnOutputConnections.begin();
       it != columnOutputConnections.end(); it++) {
    TFx *columnFx                = it->first;
    std::vector<TFxPort *> ports = it->second;
    int i;
    for (i = 0; i < ports.size(); i++) ports.at(i)->setFx(columnFx);
  }
}

//-----------------------------------------------------------------------------

void setChildren(
    TXsheet *xsh,
    const std::map<TStageObjectId, std::vector<TStageObjectId>> &children) {
  std::map<TStageObjectId, std::vector<TStageObjectId>>::const_iterator it;
  for (it = children.begin(); it != children.end(); it++) {
    TStageObjectId id                       = it->first;
    std::vector<TStageObjectId> childrenIds = it->second;
    std::vector<TStageObjectId>::iterator it2;
    for (it2 = childrenIds.begin(); it2 != childrenIds.end(); it2++)
      xsh->setStageObjectParent(*it2, id);
  }
}

//-----------------------------------------------------------------------------

void setParents(TXsheet *xsh,
                const std::map<TStageObjectId, TStageObjectId> &parents) {
  std::map<TStageObjectId, TStageObjectId>::const_iterator it;
  for (it = parents.begin(); it != parents.end(); it++)
    xsh->setStageObjectParent(it->first, it->second);
}
//-----------------------------------------------------------------------------

bool isConnectedToXsheet(TFx *fx) {
  if (!fx) return false;
  int i, count = fx->getInputPortCount();
  bool xsheetConnected = false;
  for (i = 0; i < count; i++) {
    TFx *inputFx = fx->getInputPort(i)->getFx();
    if (dynamic_cast<TXsheetFx *>(inputFx)) return true;
    xsheetConnected = xsheetConnected || isConnectedToXsheet(inputFx);
  }
  return xsheetConnected;
}

//-----------------------------------------------------------------------------

// clones in outerDag fx and all effects contained in the subtree with root in
// fx
void bringFxOut(TFx *fx, std::map<TFx *, std::pair<TFx *, int>> &fxs,
                FxDag *outerDag, const GroupData &fxGroupData) {
  if (!fx) return;

  TFx *actualFx = getActualFx(fx);
  if (fx != actualFx) {
    // Zerary Column case
    TFx *outerFx = getActualFx(fxs[fx].first);

    int i, inputPortsCount = actualFx->getInputPortCount();
    for (i = 0; i < inputPortsCount; ++i) {
      TFx *inputFx = actualFx->getInputPort(i)->getFx();
      if (!inputFx) continue;

      bringFxOut(inputFx, fxs, outerDag, fxGroupData);
      outerFx->getInputPort(i)->setFx(fxs[inputFx].first);
    }

    return;
  }

  // Common case
  if (contains(fxs, fx)) return;

  TFx *outerFx     = fx->clone(false);
  TOutputFx *outFx = dynamic_cast<TOutputFx *>(outerFx);
  if (!outFx) {
    outerDag->getInternalFxs()->addFx(outerFx);
    outerDag->assignUniqueId(outerFx);
  } else
    outerDag->addOutputFx(outFx);

  TFxAttributes *attr = outerFx->getAttributes();
  attr->setDagNodePos(fx->getAttributes()->getDagNodePos());

  // Put in the right Fx group if needed
  attr->removeFromAllGroup();
  if (!fxGroupData.m_groupIds.empty()) {
    int i;
    for (i = 0; i < fxGroupData.m_groupIds.size(); i++) {
      attr->setGroupId(fxGroupData.m_groupIds[i]);
      attr->setGroupName(fxGroupData.m_groupNames[i]);
    }
    for (i = 0;
         i < fxGroupData.m_groupIds.size() && fxGroupData.m_editingGroup >= 0;
         i++)
      attr->editGroup();
  }

  int columnIndex = -1;
  bool firstIndex = true;

  int i, inputPortsCount = fx->getInputPortCount();
  for (i = 0; i < inputPortsCount; ++i) {
    TFx *inputFx = fx->getInputPort(i)->getFx();
    if (!inputFx) continue;

    bringFxOut(inputFx, fxs, outerDag, fxGroupData);
    outerFx->getInputPort(i)->setFx(fxs[inputFx].first);

    if (firstIndex) {
      columnIndex = fxs[inputFx].second;
      firstIndex  = false;
    }
  }

  fxs[fx] = std::pair<TFx *, int>(outerFx, columnIndex);
}

//-----------------------------------------------------------------------------

TFx *explodeFxSubTree(TFx *innerFx, std::map<TFx *, std::pair<TFx *, int>> &fxs,
                      FxDag *outerDag, TXsheet *outerXsheet, FxDag *innerDag,
                      const GroupData &fxGroupData,
                      const std::vector<TFxPort *> &outPorts) {
  TXsheetFx *xsheetFx = dynamic_cast<TXsheetFx *>(innerFx);
  if (!xsheetFx) {
    if (innerDag->getCurrentOutputFx() == innerFx)
      innerFx = innerFx->getInputPort(0)->getFx();
    if (!innerFx) return nullptr;
    bringFxOut(innerFx, fxs, outerDag, fxGroupData);
    TOutputFx *outFx = dynamic_cast<TOutputFx *>(innerFx);
    if (outFx)
      return fxs[outFx->getInputPort(0)->getFx()].first;
    else
      return fxs[innerFx].first;
  } else {
    TFxSet *innerTerminals = innerDag->getTerminalFxs();
    int i, terminalCount = innerTerminals->getFxCount();
    std::multimap<int, TFx *> sortedFx;
    for (i = 0; i < terminalCount; i++) {
      TFx *terminalFx = innerTerminals->getFx(i);
      bringFxOut(terminalFx, fxs, outerDag, fxGroupData);
      // of the fxs of one column, the last one first
      const std::pair<TFx *, int> &fx = fxs[terminalFx];
      sortedFx.emplace_hint(sortedFx.lower_bound(fx.second), fx.second,
                            fx.first);
    }
    // Xsheet nodes can be "merged" if:
    // a) the subxsheet node is directly connected to the Xsheet node in the
    // parent fxdag, AND b) only the active output node is connected to the
    // Xsheet node in the child fxdag
    if (outPorts.empty() && xsheetFx->getOutputConnectionCount() == 1) {
      if (innerDag->getCurrentOutputFx() ==
          xsheetFx->getOutputConnection(0)->getOwnerFx())
        return nullptr;
    }

    // in case no nodes connected to the xsheet the xsheet node will not be
    // merged, but will just be removed
    if (terminalCount == 0) {
      fxs[innerFx] = std::pair<TFx *, int>(nullptr, -1);
      return innerFx;  // just to return non-zero value
    }

    TFx *root = sortedFx.begin()->second;

    // If only one node is connected to the Xsheet node, then skip bringing it
    // out.
    if (terminalCount == 1) {
      fxs[innerFx] = std::pair<TFx *, int>(root, sortedFx.begin()->first);
      return root;
    }

    // Replace the child Xsheet node by the Over Fx node
    TFx *overFx = TFx::create("overFx");
    outerDag->assignUniqueId(overFx);
    outerDag->getInternalFxs()->addFx(overFx);
    setFxParamToCurrentScene(overFx, outerXsheet);
    TPointD pos = root->getAttributes()->getDagNodePos();
    overFx->getAttributes()->setDagNodePos((pos == TConst::nowhere)
                                               ? TConst::nowhere
                                               : TPointD(pos.x + 150, pos.y));

    const TFxPortDG *group = overFx->dynamicPortGroup(0);
    for (int i = 0; i < sortedFx.size(); i++) {
      TFxPort *port = new TRasterFxPort;
      if (!overFx->addInputPort(group->portsPrefix() + std::to_string(i + 1),
                                port, 0))
        delete port;
    }

    int portId      = sortedFx.size() - 1;
    int columnIndex = -1;
    for (auto it = sortedFx.begin(); it != sortedFx.end(); ++it, --portId) {
      TFx *fx = it->second;
      assert(fx);

      overFx->getInputPort(portId)->setFx(fx);
      outerDag->removeFromXsheet(fx);
      // set the firstly-found column index
      if (columnIndex == -1) columnIndex = it->first;
    }

    // register fx
    fxs[innerFx] = std::pair<TFx *, int>(overFx, columnIndex);

    return overFx;
  }
}

//-----------------------------------------------------------------------------

// brings in xsh obj and all objects contained in the subtree with root in obj
void bringObjectOut(
    TStageObject *obj, TXsheet *xsh,
    std::map<TStageObjectId, TStageObjectId> &ids,
    std::map<TStageObjectSpline *, TStageObjectSpline *> &splines,
    std::vector<TStageObject *> &pegObjects, int &pegbarIndex,
    const GroupData &objGroupData, int groupId) {
  if (!obj->hasChildren()) return;
  std::list<TStageObject *> children = obj->getChildren();
  std::list<TStageObject *>::iterator it;
  for (it = children.begin(); it != children.end(); it++) {
    TStageObjectId id = (*it)->getId();
    if (id.isColumn()) continue;
    assert(id.isPegbar());
    pegbarIndex++;
    TStageObjectId outerId = TStageObjectId::PegbarId(pegbarIndex);
    // find the first available pegbar id
    while (xsh->getStageObjectTree()->getStageObject(outerId, false)) {
      pegbarIndex++;
      outerId = TStageObjectId::PegbarId(pegbarIndex);
    }
    TStageObject *outerObj =
        xsh->getStageObjectTree()->getStageObject(outerId, true);
    outerObj->setDagNodePos((*it)->getDagNodePos());
    ids[id] = outerId;
    pegObjects.push_back(outerObj);
    outerObj->addRef();  // undo make release!!!
    TStageObjectParams *params = (*it)->getParams();
    if (params->m_spline) {
      if (contains(splines, params->m_spline))
        params->m_spline = splines[params->m_spline];
      else {
        TStageObjectSpline *spline = params->m_spline->clone();
        splines[params->m_spline]  = spline;
        xsh->getStageObjectTree()->assignUniqueSplineId(spline);
        xsh->getStageObjectTree()->insertSpline(spline);
        params->m_spline = spline;
      }
    }
    outerObj->assignParams(params);
    delete params;
    outerObj->setParent(ids[obj->getId()]);
    outerObj->removeFromAllGroup();
    if (groupId != -1) {
      outerObj->setGroupId(groupId);
      outerObj->setGroupName(L"Group " + std::to_wstring(groupId));
    }
    if (!objGroupData.m_groupIds.empty()) {
      int i;
      for (i = 0; i < objGroupData.m_groupIds.size(); i++) {
        outerObj->setGroupId(objGroupData.m_groupIds[i]);
        outerObj->setGroupName(objGroupData.m_groupNames[i]);
      }
      for (i = 0; i < objGroupData.m_groupIds.size() &&
                  objGroupData.m_editingGroup >= 0;
           i++)
        outerObj->editGroup();
    }
    bringObjectOut(*it, xsh, ids, splines, pegObjects, pegbarIndex,
                   objGroupData, groupId);
  }
}

//-----------------------------------------------------------------------------

std::set<int> explodeStageObjects(
    TXsheet *xsh, TXsheet *subXsh, int index, const TStageObjectId &parentId,
    const GroupData &objGroupData, const TPointD &subPos,
    const GroupData &fxGroupData, std::vector<TStageObject *> &pegObjects,
    std::map<TFx *, std::pair<TFx *, int>> &fxs,
    std::map<TStageObjectSpline *, TStageObjectSpline *> &splines,
    std::map<TStageObjectId, TStageObjectId> &ids, bool onlyColumn) {
  /*- SubXsheet, 親Xsheet両方のツリーを取得 -*/
  TStageObjectTree *innerTree = subXsh->getStageObjectTree();
  TStageObjectTree *outerTree = xsh->getStageObjectTree();
  // innerSpline->outerSpline
  int groupId = -1;  // outerTree->getNewGroupId();
  /*- Pegbarも持ち出す場合 -*/
  if (!onlyColumn) {
    // add a pegbar to represent the table
    TStageObject *table = subXsh->getStageObject(TStageObjectId::TableId);
    // find the first available pegbar index
    int pegbarIndex = 0;
    while (
        outerTree->getStageObject(TStageObjectId::PegbarId(pegbarIndex), false))
      pegbarIndex++;
    /*- 空いてるIndexのPegbarに、SubXsheetのTableを対応させる -*/
    TStageObjectId id = TStageObjectId::PegbarId(pegbarIndex);
    TStageObject *obj = outerTree->getStageObject(id, true);
    /*- 対応表に追加 -*/
    obj->setDagNodePos(table->getDagNodePos());
    ids[TStageObjectId::TableId] = id;
    pegObjects.push_back(obj);
    obj->addRef();  // undo make release!!!!
    /*- SubのTableの情報を、今作ったPegbarにコピーする -*/
    TStageObjectParams *params = table->getParams();
    if (params->m_spline) {
      if (contains(splines, params->m_spline))
        params->m_spline = splines[params->m_spline];
      else {
        TStageObjectSpline *spline = params->m_spline->clone();
        splines[params->m_spline]  = spline;
        outerTree->assignUniqueSplineId(spline);
        outerTree->insertSpline(spline);
        params->m_spline = spline;
      }
    }
    obj->assignParams(params);
    delete params;
    // a pegbar cannot be a child of column
    if (parentId.isColumn())
      obj->setParent(TStageObjectId::TableId);
    else
      obj->setParent(parentId);

    // Put in the right StageObject group if needed
    obj->removeFromAllGroup();
    groupId = outerTree->getNewGroupId();
    obj->setGroupId(groupId);
    obj->setGroupName(L"Group " + std::to_wstring(groupId));
    if (!objGroupData.m_groupIds.empty()) {
      int i;
      for (i = 0; i < objGroupData.m_groupIds.size(); i++) {
        obj->setGroupId(objGroupData.m_groupIds[i]);
        obj->setGroupName(objGroupData.m_groupNames[i]);
      }
      for (i = 0; i < objGroupData.m_groupIds.size() &&
                  objGroupData.m_editingGroup >= 0;
           i++)
        obj->editGroup();
    }
    // add all pegbar
    bringObjectOut(table, xsh, ids, splines, pegObjects, pegbarIndex,
                   objGroupData, groupId);
  }

  // add columns;
  FxDag *innerDag            = subXsh->getFxDag();
  FxDag *outerDag            = xsh->getFxDag();
  TStageObjectId tmpParentId = parentId;
  std::set<int> indexes;
  int i;
  for (i = 0; i < subXsh->getColumnCount(); i++) {
    TXshColumn *innerColumn = subXsh->getColumn(i);
    TXshColumn *outerColumn = innerColumn->clone();

    TFx *innerFx = innerColumn->getFx();
    TFx *outerFx = outerColumn->getFx();

    xsh->insertColumn(index, outerColumn);
    // the above insertion operation may increment the parentId, in case that
    // 1, the parent object is column, and
    // 2, the parent column is placed on the right side of the inserted column
    //    ( i.e. index of the parent column is equal to or higher than "index")
    if (onlyColumn && tmpParentId.isColumn() && tmpParentId.getIndex() >= index)
      tmpParentId = TStageObjectId::ColumnId(tmpParentId.getIndex() + 1);

    if (innerFx && outerFx) {
      outerFx->getAttributes()->setDagNodePos(
          innerFx->getAttributes()->getDagNodePos());
      fxs[innerColumn->getFx()] =
          std::pair<TFx *, int>(outerColumn->getFx(), outerColumn->getIndex());
      if (!innerDag->getTerminalFxs()->containsFx(innerColumn->getFx()))
        outerDag->getTerminalFxs()->removeFx(outerColumn->getFx());
    }

    TStageObjectId innerId     = TStageObjectId::ColumnId(i);
    TStageObjectId outerId     = TStageObjectId::ColumnId(index);
    TStageObject *innerCol     = innerTree->getStageObject(innerId, false);
    TStageObject *outerCol     = outerTree->getStageObject(outerId, false);
    TStageObjectParams *params = innerCol->getParams();
    if (params->m_spline) {
      if (contains(splines, params->m_spline))
        params->m_spline = splines[params->m_spline];
      else {
        TStageObjectSpline *spline = params->m_spline->clone();
        splines[params->m_spline]  = spline;
        outerTree->assignUniqueSplineId(spline);
        outerTree->insertSpline(spline);
        params->m_spline = spline;
      }
    }
    outerCol->assignParams(params);
    outerCol->setDagNodePos(innerCol->getDagNodePos());
    delete params;
    assert(outerCol && innerCol);
    ids[innerId] = outerId;
    outerCol->removeFromAllGroup();
    if (groupId != -1) {
      outerCol->setGroupId(groupId);
      outerCol->setGroupName(L"Group " + std::to_wstring(groupId));
    }

    if (onlyColumn) outerCol->setParent(tmpParentId);

    // Put in the right StageObject group if needed
    if (!objGroupData.m_groupIds.empty()) {
      int j;
      for (j = 0; j < objGroupData.m_groupIds.size(); j++) {
        outerCol->setGroupId(objGroupData.m_groupIds[j]);
        outerCol->setGroupName(objGroupData.m_groupNames[j]);
      }
      for (j = 0; j < objGroupData.m_groupIds.size() &&
                  objGroupData.m_editingGroup >= 0;
           j++)
        outerCol->editGroup();
    }

    // Put in the right Fx group if needed
    if (outerFx && !fxGroupData.m_groupIds.empty()) {
      int j;
      for (j = 0; j < fxGroupData.m_groupIds.size(); j++) {
        outerColumn->getFx()->getAttributes()->setGroupId(
            fxGroupData.m_groupIds[j]);
        outerColumn->getFx()->getAttributes()->setGroupName(
            fxGroupData.m_groupNames[j]);
      }
      for (j = 0;
           j < fxGroupData.m_groupIds.size() && fxGroupData.m_editingGroup >= 0;
           j++)
        outerColumn->getFx()->getAttributes()->editGroup();
    }
    indexes.insert(index);
    index++;
  }

  // setting column parents
  for (i = 0; i < subXsh->getColumnCount() && !onlyColumn; i++) {
    TStageObjectId innerId = TStageObjectId::ColumnId(i);
    TStageObject *innerCol = innerTree->getStageObject(innerId, false);
    xsh->setStageObjectParent(ids[innerId], ids[innerCol->getParent()]);
  }

  TPointD middlePoint;
  int objCount = 0;
  std::map<TStageObjectId, TStageObjectId>::iterator it;
  for (it = ids.begin(); it != ids.end(); it++) {
    TStageObject *innerObj = innerTree->getStageObject(it->first, false);
    if (!innerObj) continue;

    const TPointD &pos = innerObj->getDagNodePos();
    if (pos == TConst::nowhere) continue;

    middlePoint = middlePoint + pos;
    ++objCount;
  }
  middlePoint = TPointD(middlePoint.x / objCount, middlePoint.y / objCount);

  // faccio in modo che tutti i nodi estratti siano centrati in middlePoint
  // Li metto poi in un gruppo
  TPointD offset = middlePoint - subPos;
  for (it = ids.begin(); it != ids.end(); it++) {
    TStageObject *outerObj = outerTree->getStageObject(it->second, false);
    if (!outerObj) continue;
    /*outerObj->setGroupId(groupId);
outerObj->setGroupName(L"Group "+toWideString(groupId));*/
    TPointD outerPos = outerObj->getDagNodePos();
    if (outerPos != TConst::nowhere) outerObj->setDagNodePos(outerPos - offset);
  }

  return indexes;
}

//-----------------------------------------------------------------------------

void explodeFxs(TXsheet *xsh, TXsheet *subXsh, const GroupData &fxGroupData,
                std::map<TFx *, std::pair<TFx *, int>> &fxs,
                const TPointD &subPos, const std::vector<TFxPort *> &outPorts,
                bool linkToXsheet) {
  FxDag *innerDag      = subXsh->getFxDag();
  FxDag *outerDag      = xsh->getFxDag();
  bool explosionLinked = false;

  // taking out all the effects that start from the xsheet.
  // xsheet node will be replaced by the over fx node if necessary.
  // root will be null if the xsheet node will not bring out to the parent
  // fxdag.
  TFx *root = explodeFxSubTree(innerDag->getXsheetFx(), fxs, outerDag, xsh,
                               innerDag, fxGroupData, outPorts);

  // in case the child and parent Xsheet nodes will be "merged"
  if (!root) {
    TFxSet *internals = innerDag->getTerminalFxs();
    for (int j = 0; j < internals->getFxCount(); j++) {
      TFx *fx = internals->getFx(j);
      outerDag->addToXsheet(fxs[fx].first);
    }
    explosionLinked = true;
  }

  // taking out all the effects that start from output nodes
  for (int i = 0; i < innerDag->getOutputFxCount(); i++) {
    TOutputFx *outFx = innerDag->getOutputFx(i);
    bool isCurrent   = (outFx == innerDag->getCurrentOutputFx());
    // the link is done before tracing from the current out put node.
    // it means that all the fxs before the output node are already exploded and
    // connected.
    if (isCurrent && explosionLinked) continue;

    TFx *root = explodeFxSubTree(outFx, fxs, outerDag, xsh, innerDag,
                                 fxGroupData, outPorts);
    // If the output node is not connected to any other node
    if (!root) continue;

    if (isCurrent) {
      // link the root node to the xsheet node if:
      // a) the subxsheet column is connected to the xsheet node, OR
      // b) the original subxsheet column will not be deleted and the exploded
      // column will be inserted.
      //    (this case happens when the subxsheet column contains multiple
      //     levels. outPorts is empty in such case)
      if (linkToXsheet)
        outerDag->addToXsheet(root);  // connect to the xsheet node
      for (int j = 0; j < outPorts.size(); j++) outPorts[j]->setFx(root);

      explosionLinked = true;
    }
  }

  // taking out all the other effects!
  TFxSet *innerInternals = innerDag->getInternalFxs();
  for (int i = 0; i < innerInternals->getFxCount(); i++) {
    TFx *fx = innerInternals->getFx(i);
    if (contains(fxs, fx)) continue;
    explodeFxSubTree(fx, fxs, outerDag, xsh, innerDag, fxGroupData, outPorts);
  }

  assert(explosionLinked);

  // cerco il punto medio tra tutti i nodi
  TPointD middlePoint(0.0, 0.0);
  int fxsCount = 0;

  std::map<TFx *, std::pair<TFx *, int>>::iterator it;
  for (it = fxs.begin(); it != fxs.end(); it++) {
    TFx *innerFx = it->first;
    if (!innerFx) continue;

    assert(innerFx->getAttributes());
    const TPointD &pos = innerFx->getAttributes()->getDagNodePos();
    if (pos == TConst::nowhere) continue;

    middlePoint = middlePoint + pos;
    ++fxsCount;
  }
  if (fxsCount > 0)
    middlePoint = TPointD(middlePoint.x / fxsCount, middlePoint.y / fxsCount);
  else
    middlePoint = TPointD(25000, 25000);  // center of the scene

  // faccio in modo che tutti i nodi estratti siano centrati in middlePoint
  // Li metto poi in un gruppo
  TPointD offset = middlePoint - subPos;
  int groupId    = outerDag->getNewGroupId();
  for (it = fxs.begin(); it != fxs.end(); it++) {
    std::pair<TFx *, int> pair = it->second;
    TFx *outerFx               = pair.first;
    // skip redundant item. in case when only one node is input to the xsheet
    // node in the inner dag
    if (!outerFx) continue;
    if (outerFx->getAttributes()->getGroupId() == groupId) continue;
    outerFx->getAttributes()->setGroupId(groupId);
    outerFx->getAttributes()->setGroupName(L"Group " +
                                           std::to_wstring(groupId));
    TPointD outerFxPos = outerFx->getAttributes()->getDagNodePos();
    if (outerFxPos != TConst::nowhere)
      outerFx->getAttributes()->setDagNodePos(outerFxPos - offset);
  }
}

//-----------------------------------------------------------------------------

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

std::set<int> explode(
    const TXsheetCmdContext &ctx, TXsheet *xsh, TXsheet *subXsh, int index,
    const TStageObjectId &parentId, const GroupData &objGroupData,
    const TPointD &stageSubPos, const GroupData &fxGroupData,
    const TPointD &fxSubPos, std::vector<TStageObject *> &pegObjects,
    std::map<TStageObjectSpline *, TStageObjectSpline *> &splines,
    const std::vector<TFxPort *> &outPorts, bool onlyColumn,
    bool linkToXsheet) {
  // innerFx->outerFxs
  std::map<TFx *, std::pair<TFx *, int>> fxs;
  // inner id->outer id
  std::map<TStageObjectId, TStageObjectId> objIds;
  std::set<int> indexes = explodeStageObjects(
      xsh, subXsh, index, parentId, objGroupData, stageSubPos, fxGroupData,
      pegObjects, fxs, splines, objIds, onlyColumn);
  explodeFxs(xsh, subXsh, fxGroupData, fxs, fxSubPos, outPorts, linkToXsheet);

  // reset grammers for all parameters brought out to the parent xsheet
  TSyntax::Grammar *grammer = xsh->getStageObjectTree()->getGrammar();
  for (const auto &id : objIds) {
    TStageObject *obj = xsh->getStageObject(id.second);
    for (int c = 0; c != TStageObject::T_ChannelCount; ++c)
      obj->getParam((TStageObject::Channel)c)->setGrammar(grammer);
    if (const PlasticSkeletonDeformationP &sd =
            obj->getPlasticSkeletonDeformation())
      sd->setGrammar(grammer);
  }

  std::map<TFx *, TFx *> fxMap;
  for (auto it = fxs.begin(); it != fxs.end(); ++it) {
    if (it->second.first == nullptr) continue;
    setGrammerToParams(it->second.first->getParams(), grammer);
    fxMap[it->first] = it->second.first;
  }

  if (ctx.contentsMoved) ctx.contentsMoved(subXsh, xsh, false, objIds, fxMap);

  return indexes;
}

bool hasPegbarsAbove(TXsheet *xsh, const std::set<int> &indices) {
  for (auto itr = indices.cbegin(); itr != indices.cend(); itr++) {
    TStageObjectId id =
        xsh->getStageObjectParent(TStageObjectId::ColumnId(*itr));
    // check the parent node
    if (id.isPegbar() || id.isCamera()) return true;
  }
  return false;
}

//-----------------------------------------------------------------------------

void bringPegbarsInsideChildXsheet(
    TXsheet *xsh, TXsheet *childXsh, std::set<int> indices,
    std::set<int> newIndices,
    std::map<TStageObjectId, TStageObjectId> &idTable) {
  // columns in the child xsheet are all connected to the table for now.
  // so we need to take parental connection information from the parent xsheet.

  // retrieve all pegbars used from copied columns
  std::set<TStageObjectId> pegbarIds;

  std::set<int>::iterator itr     = indices.begin();
  std::set<int>::iterator new_itr = newIndices.begin();
  while (itr != indices.end()) {
    TStageObjectId id =
        xsh->getStageObjectParent(TStageObjectId::ColumnId(*itr));

    TStageObjectId newCol = TStageObjectId::ColumnId(*new_itr);
    if (id.isPegbar() || id.isCamera())
      childXsh->setStageObjectParent(newCol, id);
    /*- Columnの上流のPegbar/Cameraを格納していく -*/
    while (id.isPegbar() || id.isCamera()) {
      pegbarIds.insert(id);
      id = xsh->getStageObjectParent(id);
    }
    itr++;
    new_itr++;
  }

  std::set<TStageObjectId>::iterator pegbarIt;
  for (pegbarIt = pegbarIds.begin(); pegbarIt != pegbarIds.end(); ++pegbarIt) {
    TStageObjectId id        = *pegbarIt;
    TStageObjectParams *data = xsh->getStageObject(id)->getParams();
    TStageObject *obj        = childXsh->getStageObject(id);
    obj->assignParams(data);
    delete data;
    obj->setParent(xsh->getStageObjectParent(id));

    // reset grammers of all parameters or they fails to refer to other
    // parameters via expression
    for (int c = 0; c != TStageObject::T_ChannelCount; ++c)
      childXsh->getStageObjectTree()->setGrammar(
          obj->getParam((TStageObject::Channel)c));

    // register pegbars to the table
    idTable[id] = id;
  }
}

//-----------------------------------------------------------------------------

void removeFx(TXsheet *xsh, TFx *fx) {
  TOutputFx *outFx = dynamic_cast<TOutputFx *>(fx);
  if (outFx) {
    xsh->getFxDag()->removeOutputFx(outFx);
    return;
  }

  TFxSet *internalFx = xsh->getFxDag()->getInternalFxs();
  TFxSet *terminalFx = xsh->getFxDag()->getTerminalFxs();

  int j;
  for (j = 0; j < fx->getInputPortCount(); j++) {
    TFxPort *inputPort = fx->getInputPort(j);
    TFx *inputFx       = inputPort->getFx();
    if (inputFx && j == 0) {
      int k;
      for (k = fx->getOutputConnectionCount() - 1; k >= 0; k--) {
        TFxPort *outputPort = fx->getOutputConnection(k);
        outputPort->setFx(inputFx);
      }
      if (terminalFx->containsFx(fx)) {
        terminalFx->removeFx(fx);
        terminalFx->addFx(inputFx);
      }
    }
    int i;
    for (i = fx->getOutputConnectionCount() - 1; i >= 0; i--)
      fx->getOutputConnection(i)->setFx(inputPort->getFx());
    inputPort->setFx(0);
  }
  internalFx->removeFx(fx);
}

//-----------------------------------------------------------------------------

// What the sheet was before columns are collapsed: undoing needs it.
struct SheetBeforeCollapse {
  std::set<int> m_columns;
  std::unique_ptr<StageObjectsDataCore> m_data;
  std::map<TFx *, std::vector<TFxPort *>> m_columnOutputConnections;
  std::map<TStageObjectId, std::vector<TStageObjectId>> m_children;
  std::map<TStageObjectId, TStageObjectId> m_parents;

  SheetBeforeCollapse(TXsheet *xsh, const std::set<int> &columns)
      : m_columns(columns), m_data(new StageObjectsDataCore) {
    m_data->storeColumns(columns, xsh, 0);
    m_data->storeColumnFxs(columns, xsh, 0);
    getColumnOutputConnections(xsh, columns, m_columnOutputConnections);
    getChildren(xsh, columns, m_children);
    getParents(xsh, columns, m_parents);
  }
};

//-----------------------------------------------------------------------------

// The new sub-xsheet has the resolutions, the sizes and the current one of the
// sheet's cameras.
void copyCameras(TXsheet *xsh, TXsheet *childXsh) {
  TStageObjectTree *parentTree = xsh->getStageObjectTree();
  TStageObjectTree *childTree  = childXsh->getStageObjectTree();

  int found = 0;
  for (int i = 0; found < parentTree->getCameraCount(); i++) {
    const TStageObjectId id = TStageObjectId::CameraId(i);
    // a deleted camera leaves a hole in the numbers
    TStageObject *parentCamera = parentTree->getStageObject(id, false);
    if (!parentCamera) continue;
    found++;
    if (!parentCamera->getCamera()) continue;
    // created if the sub-xsheet does not have it
    TCamera *childCamera = childTree->getStageObject(id)->getCamera();
    if (!childCamera) continue;
    childCamera->setRes(parentCamera->getCamera()->getRes());
    childCamera->setSize(parentCamera->getCamera()->getSize());
  }
  childTree->setCurrentCameraId(parentTree->getCurrentCameraId());
}

//-----------------------------------------------------------------------------

// Puts what \p data has, clones of the columns and of what goes with them, in
// a new sub-xsheet, and that in the place of the first of the columns.
TXsheet *collapse(const std::set<int> &columns,
                  const StageObjectsDataCore &data, bool withParents,
                  bool onlyColumns, const TXsheetCmdContext &ctx) {
  TXsheet *xsh   = ctx.xsheet->getXsheet();
  TXshLevel *xl  = ctx.scene->getScene()->createNewLevel(CHILD_XSHLEVEL);
  const int col  = *columns.begin();
  TXsheet *child = xl->getChildLevel()->getXsheet();

  std::set<int> newColumns;
  std::list<int> restoredSplineIds;
  std::map<TStageObjectId, TStageObjectId> idTable;
  std::map<TFx *, TFx *> fxTable;
  data.restoreObjects(newColumns, restoredSplineIds, child, 0, idTable,
                      fxTable);
  if (withParents)
    bringPegbarsInsideChildXsheet(xsh, child, columns, newColumns, idTable);
  if (ctx.contentsMoved) ctx.contentsMoved(xsh, child, true, idTable, fxTable);
  child->updateFrameCount();

  std::set<int> toRemove = columns;
  TColumnCmd::removeColumns(toRemove, ctx, onlyColumns);

  xsh->insertColumn(col);
  const int rowCount = child->getFrameCount();
  for (int r = 0; r < rowCount; ++r)
    xsh->setCell(r, col, TXshCell(xl, TFrameId(r + 1)));

  // the sub-xsheet's column hangs on the table, whether the pegbars went into
  // it or not
  xsh->getStageObject(TStageObjectId::ColumnId(col))
      ->setParent(TStageObjectId::TableId);
  xsh->updateFrameCount();
  return child;
}

//-----------------------------------------------------------------------------

void notifyCollapsed(const TXsheetCmdContext &ctx) {
  ctx.xsheet->notifyXsheetChanged();
  ctx.scene->setDirtyFlag(true);
  ctx.object->notifyObjectIdSwitched();
}

//-----------------------------------------------------------------------------

//=============================================================================
// CollapseUndo
//-----------------------------------------------------------------------------

class CollapseUndo : public TUndo {
protected:
  TXsheetCmdContext m_ctx;
  SheetBeforeCollapse m_before;
  StageObjectsDataCore m_newData;
  int m_columnIndex;

  void doUndo() const {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    xsh->removeColumn(m_columnIndex);
    std::set<int> indices = m_before.m_columns;
    std::list<int> restoredSplineIds;
    m_before.m_data->restoreObjects(indices, restoredSplineIds, xsh, 0);
    setColumnOutputConnections(m_before.m_columnOutputConnections);
    setChildren(xsh, m_before.m_children);
    setParents(xsh, m_before.m_parents);

    if (m_ctx.moveColumnSelection)
      m_ctx.moveColumnSelection(m_before.m_columns);
  }

  void doRedo(bool deleteOnlyColumns) const {
    TXsheet *xsh                  = m_ctx.xsheet->getXsheet();
    std::set<int> indicesToRemove = m_before.m_columns;
    std::map<TFx *, std::vector<TFxPort *>> columnOutputConnections;
    getColumnOutputConnections(xsh, m_before.m_columns,
                               columnOutputConnections);
    TColumnCmd::removeColumns(indicesToRemove, m_ctx, deleteOnlyColumns);
    setColumnOutputConnections(columnOutputConnections);
    std::set<int> indices;
    indices.insert(m_columnIndex);
    std::list<int> restoredSplineIds;
    m_newData.restoreObjects(indices, restoredSplineIds, xsh, 0);
    if (m_ctx.moveColumnSelection) m_ctx.moveColumnSelection({m_columnIndex});
  }

public:
  //! After the columns were collapsed.
  CollapseUndo(SheetBeforeCollapse before, const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_before(std::move(before))
      , m_columnIndex(*m_before.m_columns.begin()) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    m_newData.storeColumns({m_columnIndex}, xsh, 0);
    m_newData.storeColumnFxs({m_columnIndex}, xsh, 0);
  }

  void undo() const override {
    doUndo();
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.object->notifyObjectIdSwitched();
  }

  void redo() const override {
    doRedo(false);
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.object->notifyObjectIdSwitched();
  }
  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Collapse"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
// CollapseFxUndo
//-----------------------------------------------------------------------------

class CollapseFxUndo final : public CollapseUndo {
  std::set<TFx *> m_fxs;
  std::map<TFx *, FxConnections> m_fxConnections;

public:
  CollapseFxUndo(SheetBeforeCollapse before, const std::set<TFx *> &fxs,
                 const std::map<TFx *, FxConnections> &fxConnections,
                 const TXsheetCmdContext &ctx)
      : CollapseUndo(std::move(before), ctx)
      , m_fxs(fxs)
      , m_fxConnections(fxConnections) {
    for (TFx *fx : m_fxs) fx->addRef();
  }

  ~CollapseFxUndo() {
    for (auto const &e : m_fxs) e->release();
  }

  void undo() const override {
    doUndo();
    TXsheet *xsh        = m_ctx.xsheet->getXsheet();
    TFxSet *internalFxs = xsh->getFxDag()->getInternalFxs();
    TFxSet *terminalFxs = xsh->getFxDag()->getTerminalFxs();
    for (auto const &e : m_fxs)
      if (!internalFxs->containsFx(e)) {
        TOutputFx *outFx = dynamic_cast<TOutputFx *>(e);
        if (outFx)
          xsh->getFxDag()->addOutputFx(outFx);
        else
          internalFxs->addFx(e);
      }
    std::map<TFx *, FxConnections>::const_iterator it2;
    for (it2 = m_fxConnections.begin(); it2 != m_fxConnections.end(); it2++) {
      TFx *fx                         = it2->first;
      FxConnections connections       = it2->second;
      std::map<int, TFx *> inputLinks = connections.getInputLinks();
      std::map<int, TFx *>::const_iterator it3;
      for (it3 = inputLinks.begin(); it3 != inputLinks.end(); it3++)
        fx->getInputPort(it3->first)->setFx(it3->second);
      if (connections.isTerminal()) {
        terminalFxs->addFx(fx);
        std::vector<TFx *> noTerminalInputFxs =
            connections.getNotTerminalInputFxs();
        int i;
        for (i = 0; i < noTerminalInputFxs.size(); i++)
          if (terminalFxs->containsFx(noTerminalInputFxs[i]))
            terminalFxs->removeFx(noTerminalInputFxs[i]);
      }
      std::map<TFx *, int> outputLinks = connections.getOutputLinks();
      std::map<TFx *, int>::const_iterator it4;
      for (it4 = outputLinks.begin(); it4 != outputLinks.end(); it4++)
        it4->first->getInputPort(it4->second)->setFx(fx);
    }
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.object->notifyObjectIdSwitched();
  }

  void redo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    std::map<TFx *, std::vector<TFxPort *>> roots =
        isConnected(m_before.m_columns, m_fxs, xsh);
    doRedo(true);
    std::set<TFx *>::const_iterator it2;
    for (it2 = m_fxs.begin(); it2 != m_fxs.end(); it2++) removeFx(xsh, *it2);
    if (roots.size() == 1) {
      TFx *fx                          = xsh->getColumn(m_columnIndex)->getFx();
      std::vector<TFxPort *> rootPorts = roots.begin()->second;
      int i;
      for (i = 0; i < rootPorts.size(); i++) rootPorts[i]->setFx(fx);
      xsh->getFxDag()->getTerminalFxs()->removeFx(fx);
    }

    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.object->notifyObjectIdSwitched();
  }
  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Collapse (Fx)"));
  }
};

//=============================================================================
// ExplodeChildUndoRemovingColumn
//-----------------------------------------------------------------------------

class ExplodeChildUndoRemovingColumn final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::set<int> m_newIndexs;
  int m_index;
  std::unique_ptr<StageObjectsDataCore> m_oldData;
  std::unique_ptr<StageObjectsDataCore> m_newData;
  std::map<TFx *, std::vector<TFxPort *>> m_oldColumnOutputConnections;
  std::map<TFx *, std::vector<TFxPort *>> m_newColumnOutputConnections;
  // objId->parentObjId
  std::map<TStageObjectId, TStageObjectId> m_parentIds;
  std::vector<TStageObject *> m_pegObjects;
  std::map<TStageObjectSpline *, TStageObjectSpline *> m_splines;
  TFx *m_root;
  std::set<TFx *> m_oldInternalFxs;
  std::set<TOutputFx *> m_oldOutFxs;
  std::set<TOutputFx *> m_newOutFxs;

  // to handle grouping for the subxsheet
  std::vector<int> m_objGroupIds;
  std::vector<std::wstring> m_objGroupNames;

public:
  ExplodeChildUndoRemovingColumn(
      const std::set<int> &newIndexs, int index, StageObjectsDataCore *oldData,
      StageObjectsDataCore *newData,
      const std::map<TFx *, std::vector<TFxPort *>> &columnOutputConnections,
      const std::vector<TStageObject *> &pegObjects,
      const std::map<TStageObjectSpline *, TStageObjectSpline *> &splines,
      const std::set<TFx *> &oldInternalFxs,
      const std::set<TOutputFx *> oldOutFxs, TFx *root,
      const std::vector<int> &objGroupIds,
      const std::vector<std::wstring> &objGroupNames,
      const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_newIndexs(newIndexs)
      , m_index(index)
      , m_oldData(oldData)
      , m_newData(newData)
      , m_oldColumnOutputConnections(columnOutputConnections)
      , m_pegObjects(pegObjects)
      , m_splines(splines)
      , m_root(root)
      , m_oldInternalFxs(oldInternalFxs)
      , m_oldOutFxs(oldOutFxs)
      , m_objGroupIds(objGroupIds)
      , m_objGroupNames(objGroupNames) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    std::set<int>::iterator it;
    for (it = m_newIndexs.begin(); it != m_newIndexs.end(); it++) {
      TXshColumn *column   = xsh->getColumn(*it);
      TStageObjectId colId = TStageObjectId::ColumnId(*it);
      m_parentIds[colId]   = xsh->getStageObjectParent(colId);

      TFx *columnFx = column->getFx();
      if (!columnFx) continue;

      std::vector<TFxPort *> outputConnections;
      int i;
      for (i = 0; i < columnFx->getOutputConnectionCount(); i++)
        outputConnections.push_back(columnFx->getOutputConnection(i));
      m_newColumnOutputConnections[columnFx] = outputConnections;
    }

    std::set<TOutputFx *>::iterator it2;
    for (it2 = m_oldOutFxs.begin(); it2 != m_oldOutFxs.end(); it2++)
      (*it2)->addRef();
    int i, outFxCount = xsh->getFxDag()->getOutputFxCount();
    for (i = 0; i < outFxCount; i++) {
      TOutputFx *outFx = xsh->getFxDag()->getOutputFx(i);
      m_newOutFxs.insert(outFx);
      outFx->addRef();
    }

    for (int i = 0; i < m_pegObjects.size(); i++)
      m_parentIds[m_pegObjects[i]->getId()] = m_pegObjects[i]->getParent();

    std::map<TStageObjectSpline *, TStageObjectSpline *>::iterator it3;
    for (it3 = m_splines.begin(); it3 != m_splines.end(); it3++)
      it3->second->addRef();
  }

  ~ExplodeChildUndoRemovingColumn() {
    int i;
    for (i = m_pegObjects.size() - 1; i >= 0; i--) m_pegObjects[i]->release();
    std::set<TOutputFx *>::iterator it2;
    for (it2 = m_oldOutFxs.begin(); it2 != m_oldOutFxs.end(); it2++)
      (*it2)->release();
    for (it2 = m_newOutFxs.begin(); it2 != m_newOutFxs.end(); it2++)
      (*it2)->release();
    std::map<TStageObjectSpline *, TStageObjectSpline *>::iterator it3;
    for (it3 = m_splines.begin(); it3 != m_splines.end(); it3++)
      it3->second->release();
  }

  void setEditingFxGroup(TFx *fx, int editingGroup,
                         const std::vector<int> &fxGroupIds) const {
    fx->getAttributes()->closeEditingGroup(fxGroupIds.back());
    while (fx->getAttributes()->getEditingGroupId() != editingGroup)
      fx->getAttributes()->editGroup();
    for (int i = 0; i < fx->getInputPortCount(); i++) {
      TFx *inputFx = fx->getInputPort(i)->getFx();
      if (inputFx) setEditingFxGroup(inputFx, editingGroup, fxGroupIds);
    }
  }

  void setEditingObjGroup(TStageObject *obj, int editingGroup,
                          const std::vector<int> &objGroupIds) const {
    obj->closeEditingGroup(objGroupIds.back());
    while (obj->getEditingGroupId() != editingGroup) obj->editGroup();
    std::list<TStageObject *> children = obj->getChildren();
    std::list<TStageObject *>::iterator it;
    for (it = children.begin(); it != children.end(); it++) {
      TStageObject *childeObj = *it;
      if (childeObj) setEditingObjGroup(childeObj, editingGroup, objGroupIds);
    }
  }

  void undo() const override {
    TXsheet *xsh            = m_ctx.xsheet->getXsheet();
    int editingGroup        = -1;
    TStageObjectId parentId = TStageObjectId::NoneId;
    if (m_root && m_root->getOutputConnectionCount() > 0)
      editingGroup = m_root->getOutputConnection(0)
                         ->getOwnerFx()
                         ->getAttributes()
                         ->getEditingGroupId();

    std::set<int> indexesToRemove = m_newIndexs;
    TColumnCmd::removeColumns(indexesToRemove, m_ctx, false);
    int i;
    for (i = m_pegObjects.size() - 1; i >= 0; i--) {
      TStageObjectId pegObjectId = m_pegObjects[i]->getId();
      TStageObjectId _parentId   = xsh->getStageObjectParent(pegObjectId);
      if (!contains(m_pegObjects, xsh->getStageObject(_parentId)))
        parentId = _parentId;
      if (m_ctx.object->getObjectId() == pegObjectId)
        m_ctx.object->setObjectId(TStageObjectId::TableId);
      xsh->getStageObjectTree()->removeStageObject(pegObjectId);
    }
    std::map<TStageObjectSpline *, TStageObjectSpline *>::const_iterator it;
    for (it = m_splines.begin(); it != m_splines.end(); it++) {
      TStageObjectSpline *spline = it->second;
      xsh->getStageObjectTree()->removeSpline(spline);
    }
    std::set<int> indexes;
    indexes.insert(m_index);
    std::list<int> restoredSplineIds;
    m_oldData->restoreObjects(indexes, restoredSplineIds, xsh, 0);
    setColumnOutputConnections(m_oldColumnOutputConnections);
    TFxSet *internals = xsh->getFxDag()->getInternalFxs();
    for (i = internals->getFxCount() - 1; i >= 0; i--) {
      TFx *fx = internals->getFx(i);
      if (m_oldInternalFxs.find(fx) == m_oldInternalFxs.end())
        internals->removeFx(fx);
    }
    std::set<TOutputFx *>::const_iterator it2;
    for (it2 = m_newOutFxs.begin(); it2 != m_newOutFxs.end(); it2++) {
      if (m_oldOutFxs.find(*it2) == m_oldOutFxs.end())
        xsh->getFxDag()->removeOutputFx(*it2);
    }
    if (m_ctx.moveColumnSelection) m_ctx.moveColumnSelection({m_index});
    // reinsert in groups
    TStageObject *obj = xsh->getStageObject(TStageObjectId::ColumnId(m_index));
    if (parentId != TStageObjectId::NoneId) obj->setParent(parentId);
    if (!m_objGroupIds.empty()) {
      TStageObjectId parentId = obj->getParent();
      TStageObject *parentObj = xsh->getStageObject(parentId);
      int i;
      for (i = 0; i < m_objGroupIds.size(); i++) {
        obj->setGroupId(m_objGroupIds[i]);
        obj->setGroupName(m_objGroupNames[i]);
      }
      for (i = 0;
           i < m_objGroupIds.size() && parentObj->getEditingGroupId() >= 0; i++)
        obj->editGroup();
    }
    std::vector<int> fxGroupIds;
    if (m_root) fxGroupIds = m_root->getAttributes()->groupIds();
    if (!fxGroupIds.empty()) {
      // recupero l'id del gruppo che si sta editando!
      TFx *colFx = xsh->getColumn(m_index)->getFx();
      assert(colFx);
      colFx->getAttributes()->closeEditingGroup(fxGroupIds.back());
      while (colFx->getAttributes()->getEditingGroupId() != editingGroup)
        colFx->getAttributes()->editGroup();
    }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    TStageObject *obj = xsh->getStageObject(TStageObjectId::ColumnId(m_index));
    TStageObjectId parentId = obj->getParent();
    TStageObject *parentObj = xsh->getStageObject(parentId);

    int objEditingGroup = -1;
    if (parentObj->isGrouped())
      objEditingGroup = parentObj->getEditingGroupId();

    TXshColumn *column = xsh->getColumn(m_index);
    assert(column);
    TFx *columnFx = column->getFx();
    assert(columnFx);
    int i;
    std::vector<TFxPort *> outPorts;
    for (i = 0; i < columnFx->getOutputConnectionCount(); i++)
      outPorts.push_back(columnFx->getOutputConnection(i));
    xsh->removeColumn(m_index);
    std::set<int> indexes = m_newIndexs;
    for (i = m_pegObjects.size() - 1; i >= 0; i--)
      xsh->getStageObjectTree()->insertStageObject(m_pegObjects[i]);
    std::map<TStageObjectSpline *, TStageObjectSpline *>::const_iterator it3;
    for (it3 = m_splines.begin(); it3 != m_splines.end(); it3++)
      xsh->getStageObjectTree()->insertSpline(it3->second);
    std::list<int> restoredSplineIds;
    m_newData->restoreObjects(indexes, restoredSplineIds, xsh, 0);
    for (i = 0; i < m_pegObjects.size(); i++)
      xsh->setStageObjectParent(m_pegObjects[i]->getId(),
                                m_parentIds.at(m_pegObjects[i]->getId()));
    std::set<int>::const_iterator it;
    for (it = m_newIndexs.begin(); it != m_newIndexs.end(); it++) {
      TStageObjectId colId    = TStageObjectId::ColumnId(*it);
      TStageObjectId parentId = m_parentIds.at(colId);
      xsh->setStageObjectParent(colId, m_parentIds.at(colId));
      TStageObject *obj       = xsh->getStageObject(colId);
      TStageObject *parentObj = xsh->getStageObject(parentId);
      if (parentObj->isGrouped()) {
        std::vector<int> idStack             = parentObj->groupIds();
        std::vector<std::wstring> groupstack = parentObj->groupNames();
        for (int i = 0; i < idStack.size(); i++) {
          obj->setGroupId(idStack[i]);
          obj->setGroupName(groupstack[i]);
        }
        int editedGroup = parentObj->getEditingGroupId();
        while (editedGroup != -1 && obj->getEditingGroupId() != editedGroup)
          obj->editGroup();
      }
    }
    setColumnOutputConnections(m_newColumnOutputConnections);
    for (i = 0; i < outPorts.size() && m_root; i++) outPorts[i]->setFx(m_root);
    std::set<TOutputFx *>::const_iterator it2;
    for (it2 = m_newOutFxs.begin(); it2 != m_newOutFxs.end(); it2++) {
      if (m_oldOutFxs.find(*it2) == m_oldOutFxs.end())
        xsh->getFxDag()->addOutputFx(*it2);
    }
    if (m_ctx.moveColumnSelection) m_ctx.moveColumnSelection(m_newIndexs);
    std::vector<int> fxGroupIds;
    if (m_root) fxGroupIds = m_root->getAttributes()->groupIds();
    if (!fxGroupIds.empty()) {
      // recupero l'id del gruppo che si sta editando!
      int editingGroup = -1;
      if (m_root->getOutputConnectionCount() > 0)
        editingGroup = m_root->getOutputConnection(0)
                           ->getOwnerFx()
                           ->getAttributes()
                           ->getEditingGroupId();
      setEditingFxGroup(m_root, editingGroup, fxGroupIds);
    }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Explode"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
// ExplodeChildUndo
//-----------------------------------------------------------------------------

class ExplodeChildUndoWithoutRemovingColumn final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::set<int> m_newIndexs;
  int m_index, m_from, m_to;

  std::unique_ptr<TCellDataCore> m_cellData;
  std::unique_ptr<StageObjectsDataCore> m_newData;
  std::map<TFx *, std::vector<TFxPort *>> m_newColumnOutputConnections;
  std::vector<TStageObject *> m_pegObjects;
  std::map<TStageObjectSpline *, TStageObjectSpline *> m_splines;
  std::set<TFx *> m_oldInternalFxs;
  std::set<TOutputFx *> m_oldOutFxs;
  std::set<TOutputFx *> m_newOutFxs;

  // to handle grouping for the subxsheet
  std::vector<int> m_objGroupIds;
  std::vector<std::wstring> m_objGroupNames;

public:
  ExplodeChildUndoWithoutRemovingColumn(
      const std::set<int> &newIndexs, int index, int from, int to,
      TCellDataCore *cellData, StageObjectsDataCore *newData,
      std::vector<TStageObject *> pegObjects,
      const std::map<TStageObjectSpline *, TStageObjectSpline *> &splines,
      const std::set<TFx *> &oldInternalFxs,
      const std::set<TOutputFx *> oldOutFxs,
      const std::vector<int> &objGroupIds,
      const std::vector<std::wstring> &objGroupNames,
      const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_newIndexs(newIndexs)
      , m_index(index)
      , m_from(from)
      , m_to(to)
      , m_cellData(cellData)
      , m_newData(newData)
      , m_pegObjects(pegObjects)
      , m_splines(splines)
      , m_oldInternalFxs(oldInternalFxs)
      , m_oldOutFxs(oldOutFxs)
      , m_objGroupIds(objGroupIds)
      , m_objGroupNames(objGroupNames) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    std::set<int>::iterator it;
    for (it = m_newIndexs.begin(); it != m_newIndexs.end(); it++) {
      TXshColumn *column = xsh->getColumn(*it);
      TFx *columnFx      = column->getFx();
      std::vector<TFxPort *> outputConnections;
      int i;
      for (i = 0; i < columnFx->getOutputConnectionCount(); i++)
        outputConnections.push_back(columnFx->getOutputConnection(i));
      m_newColumnOutputConnections[columnFx] = outputConnections;
    }
    std::set<TOutputFx *>::iterator it2;
    for (it2 = m_oldOutFxs.begin(); it2 != m_oldOutFxs.end(); it2++)
      (*it2)->addRef();
    int i, outFxCount = xsh->getFxDag()->getOutputFxCount();
    for (i = 0; i < outFxCount; i++) {
      TOutputFx *outFx = xsh->getFxDag()->getOutputFx(i);
      m_newOutFxs.insert(outFx);
      outFx->addRef();
    }
  }

  ~ExplodeChildUndoWithoutRemovingColumn() {
    int i;
    for (i = m_pegObjects.size() - 1; i >= 0; i--) m_pegObjects[i]->release();
    std::set<TOutputFx *>::iterator it2;
    for (it2 = m_oldOutFxs.begin(); it2 != m_oldOutFxs.end(); it2++)
      (*it2)->release();
    for (it2 = m_newOutFxs.begin(); it2 != m_newOutFxs.end(); it2++)
      (*it2)->release();
  }

  void undo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    std::set<int> indexesToRemove = m_newIndexs;
    TColumnCmd::removeColumns(indexesToRemove, m_ctx, false);
    int i;
    for (i = m_pegObjects.size() - 1; i >= 0; i--)
      xsh->getStageObjectTree()->removeStageObject(m_pegObjects[i]->getId());
    std::set<int> indexes;
    indexes.insert(m_index);
    int to    = m_to;
    int index = m_index;
    m_cellData->getCells(xsh, m_from, m_index, to, index, false, false);
    TFxSet *internals = xsh->getFxDag()->getInternalFxs();
    for (i = internals->getFxCount() - 1; i >= 0; i--) {
      TFx *fx = internals->getFx(i);
      if (m_oldInternalFxs.find(fx) == m_oldInternalFxs.end())
        internals->removeFx(fx);
    }
    std::set<TOutputFx *>::const_iterator it;
    for (it = m_newOutFxs.begin(); it != m_newOutFxs.end(); it++) {
      if (m_oldOutFxs.find(*it) == m_oldOutFxs.end())
        xsh->getFxDag()->removeOutputFx(*it);
    }
    if (m_ctx.moveColumnSelection) m_ctx.moveColumnSelection({m_index});
    // reinsert in groups
    if (!m_objGroupIds.empty()) {
      TStageObject *obj =
          xsh->getStageObject(TStageObjectId::ColumnId(m_index));
      TStageObjectId parentId = obj->getParent();
      TStageObject *parentObj = xsh->getStageObject(parentId);
      int i;
      for (i = 0; i < m_objGroupIds.size(); i++) {
        obj->setGroupId(m_objGroupIds[i]);
        obj->setGroupName(m_objGroupNames[i]);
      }
      for (i = 0;
           i < m_objGroupIds.size() && parentObj->getEditingGroupId() >= 0; i++)
        obj->editGroup();
    }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    xsh->clearCells(m_from, m_index, m_to - m_from + 1);
    std::set<int> indexes = m_newIndexs;
    int i;
    for (i = m_pegObjects.size() - 1; i >= 0; i--)
      xsh->getStageObjectTree()->insertStageObject(m_pegObjects[i]);
    std::list<int> restoredSplineIds;
    m_newData->restoreObjects(indexes, restoredSplineIds, xsh, 0);
    setColumnOutputConnections(m_newColumnOutputConnections);
    std::set<TOutputFx *>::const_iterator it;
    for (it = m_newOutFxs.begin(); it != m_newOutFxs.end(); it++) {
      if (m_oldOutFxs.find(*it) == m_oldOutFxs.end())
        xsh->getFxDag()->addOutputFx(*it);
    }
    if (m_ctx.moveColumnSelection) m_ctx.moveColumnSelection(m_newIndexs);
    // reinsert in groups
    if (!m_objGroupIds.empty()) {
      for (auto const &e : indexes) {
        TStageObject *obj = xsh->getStageObject(TStageObjectId::ColumnId(e));
        TStageObjectId parentId = obj->getParent();
        TStageObject *parentObj = xsh->getStageObject(parentId);
        int i;
        for (i = 0; i < m_objGroupIds.size(); i++) {
          obj->setGroupId(m_objGroupIds[i]);
          obj->setGroupName(m_objGroupNames[i]);
        }
        for (i = 0;
             i < m_objGroupIds.size() && parentObj->getEditingGroupId() >= 0;
             i++)
          obj->editGroup();
      }
    }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Explode"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
// OpenUndo
//-----------------------------------------------------------------------------

class OpenUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  int m_row, m_col;

public:
  OpenUndo(int row, int col, const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_row(row), m_col(col) {}

  void undo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    int row, col;
    scene->getChildStack()->closeChild(row, col);
    m_ctx.xsheet->setXsheet(scene->getXsheet());
  }

  void redo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    scene->getChildStack()->openChild(m_row, m_col);
    m_ctx.xsheet->setXsheet(scene->getXsheet());
  }

  int getSize() const override { return sizeof(*this); }
};

//=============================================================================
// CloseUndo
//-----------------------------------------------------------------------------

class CloseUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  std::vector<std::pair<int, int>> m_cells;

public:
  CloseUndo(const std::vector<std::pair<int, int>> &cells,
            const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_cells(cells) {}

  void undo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    for (auto it = m_cells.rbegin(); it != m_cells.rend(); ++it)
      scene->getChildStack()->openChild(it->first, it->second);
    m_ctx.xsheet->setXsheet(scene->getXsheet());
  }

  void redo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    for (size_t i = 0; i < m_cells.size(); i++) {
      int row, col;
      scene->getChildStack()->closeChild(row, col);
    }
    m_ctx.xsheet->setXsheet(scene->getXsheet());
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Close SubXsheet"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//-----------------------------------------------------------------------------

// The sheet of this cell, whose level \p shown is, has just become the
// scene's current one.
TCmdResult opened(int row, int col, const TXshCell &shown,
                  const TXsheetCmdContext &ctx) {
  const int frame = shown.isEmpty() ? 0 : shown.getFrameId().getNumber() - 1;

  if (ctx.dropSelection) ctx.dropSelection();

  TUndoManager::manager()->add(new OpenUndo(row, col, ctx));
  ctx.xsheet->setXsheet(ctx.scene->getScene()->getXsheet());
  ctx.xsheet->notifyXsheetChanged();
  ctx.column->setColumnIndex(0);
  ctx.frame->setFrameIndex(frame);
  return TCmdResult::ok();
}

TCmdResult nothingToOpen() {
  return TCmdResult::failed(uiText(
      "QObject", QT_TRANSLATE_NOOP("QObject", "Select a sub-xsheet cell.")));
}

}  // namespace

//=============================================================================
// open, close
//-----------------------------------------------------------------------------

TCmdResult TSubsheetCmd::open(int r0, int c0, int r1, int c1,
                              const TXsheetCmdContext &ctx) {
  TXsheet *xsh      = ctx.xsheet->getXsheet();
  ChildStack *stack = ctx.scene->getScene()->getChildStack();
  for (int c = c0; c <= c1; c++)
    for (int r = r0; r <= r1; r++)
      if (stack->openChild(r, c)) return opened(r, c, xsh->getCell(r, c), ctx);
  return nothingToOpen();
}

//-----------------------------------------------------------------------------

TCmdResult TSubsheetCmd::open(const std::set<int> &columns,
                              const TXsheetCmdContext &ctx) {
  TXsheet *xsh      = ctx.xsheet->getXsheet();
  ChildStack *stack = ctx.scene->getScene()->getChildStack();
  const int row     = ctx.frame->getFrame();
  const int rows    = xsh->getFrameCount();
  for (int c : columns) {
    // the frame on the screen, if the sub-xsheet is there
    const TXshCell cell = xsh->getCell(row, c);
    if (!cell.isEmpty() && stack->openChild(row, c))
      return opened(row, c, cell, ctx);
    for (int r = 0; r < rows; r++)
      if (stack->openChild(r, c)) return opened(r, c, xsh->getCell(r, c), ctx);
  }
  return nothingToOpen();
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::close(int levels, const TXsheetCmdContext &ctx) {
  if (levels < 1) return false;
  if (ctx.dropSelection) ctx.dropSelection();

  ToonzScene *scene = ctx.scene->getScene();
  ChildStack *stack = scene->getChildStack();
  levels            = std::min(levels, stack->getAncestorCount());
  if (levels == 0) return false;

  std::vector<std::pair<int, int>> cells;
  for (int i = 0; i < levels; i++) {
    int row, col;
    stack->closeChild(row, col);
    if (ctx.subsheetClosed)
      ctx.subsheetClosed(
          scene->getXsheet()->getCell(row, col).m_level.getPointer());
    cells.push_back(std::make_pair(row, col));
  }
  TUndoManager::manager()->add(new CloseUndo(cells, ctx));
  ctx.xsheet->setXsheet(scene->getXsheet());
  ctx.xsheet->notifyXsheetChanged();
  ctx.column->setColumnIndex(cells[0].second);
  ctx.frame->setFrameIndex(cells[0].first);
  return true;
}

//=============================================================================
// collapse
//-----------------------------------------------------------------------------

bool TSubsheetCmd::hasPegbars(const std::set<int> &columns,
                              const TXsheetCmdContext &ctx) {
  return hasPegbarsAbove(ctx.xsheet->getXsheet(), columns);
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::collapseColumns(const std::set<int> &columns,
                                   bool withParents,
                                   const TXsheetCmdContext &ctx) {
  if (columns.empty()) return false;
  TXsheet *xsh = ctx.xsheet->getXsheet();
  SheetBeforeCollapse before(xsh, columns);

  StageObjectsDataCore data;
  data.storeColumns(columns, xsh, StageObjectsDataCore::eDoClone);
  data.storeColumnFxs(columns, xsh, StageObjectsDataCore::eDoClone);
  TXsheet *child = collapse(columns, data, withParents, false, ctx);
  copyCameras(xsh, child);
  notifyCollapsed(ctx);

  setColumnOutputConnections(before.m_columnOutputConnections);
  TUndoManager::manager()->add(new CollapseUndo(std::move(before), ctx));
  return true;
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::collapseObjects(const std::vector<TStageObjectId> &objects,
                                   const TXsheetCmdContext &ctx) {
  std::set<int> columns;
  for (const TStageObjectId &id : objects)
    if (id.isColumn()) columns.insert(id.getIndex());
  if (columns.empty()) return false;

  TXsheet *xsh = ctx.xsheet->getXsheet();
  SheetBeforeCollapse before(xsh, columns);

  const std::vector<TStageObjectId> roots = getRoots(objects, xsh);
  // its id may be another one once the columns are gone
  TStageObject *root =
      roots.size() == 1
          ? xsh->getStageObjectTree()->getStageObject(roots[0], false)
          : nullptr;

  StageObjectsDataCore data;
  data.storeObjects(objects, xsh, StageObjectsDataCore::eDoClone);
  data.storeColumnFxs(columns, xsh, StageObjectsDataCore::eDoClone);
  collapse(columns, data, false, false, ctx);
  if (root)
    xsh->getStageObject(TStageObjectId::ColumnId(*columns.begin()))
        ->setParent(root->getId());
  notifyCollapsed(ctx);

  setColumnOutputConnections(before.m_columnOutputConnections);
  TUndoManager::manager()->add(new CollapseUndo(std::move(before), ctx));
  return true;
}

//-----------------------------------------------------------------------------

void TSubsheetCmd::getColumnsAndFxs(const std::vector<TFx *> &fxs,
                                    std::set<int> &columns,
                                    std::set<TFx *> &others) {
  for (TFx *fx : fxs) {
    if (TColumnFx *columnFx = dynamic_cast<TColumnFx *>(fx)) {
      columns.insert(columnFx->getColumnIndex());
      continue;
    }
    if (dynamic_cast<TXsheetFx *>(fx)) continue;
    // the output of the whole sheet stays
    if (dynamic_cast<TOutputFx *>(fx) &&
        dynamic_cast<TXsheetFx *>(fx->getInputPort(0)->getFx()))
      continue;
    others.insert(fx);
  }
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::collapseFxs(const std::vector<TFx *> &fxs, bool withParents,
                               const TXsheetCmdContext &ctx) {
  std::set<int> columns;
  std::set<TFx *> others;
  getColumnsAndFxs(fxs, columns, others);
  if (columns.empty()) return false;

  TXsheet *xsh = ctx.xsheet->getXsheet();
  SheetBeforeCollapse before(xsh, columns);
  std::map<TFx *, FxConnections> fxConnections;
  getFxConnections(fxConnections, others, xsh);
  // the sheet may have the only reference to an fx that goes
  std::vector<TFxP> keep(others.begin(), others.end());

  StageObjectsDataCore data;
  data.storeColumns(columns, xsh, StageObjectsDataCore::eDoClone);
  data.storeFxs(others, xsh, StageObjectsDataCore::eDoClone);
  const std::map<TFx *, std::vector<TFxPort *>> roots =
      isConnected(columns, others, xsh);
  collapse(columns, data, withParents, true, ctx);

  for (TFx *fx : others) removeFx(xsh, fx);
  if (roots.size() == 1) {
    TFx *fx = xsh->getColumn(*columns.begin())->getFx();
    for (TFxPort *port : roots.begin()->second) port->setFx(fx);
    xsh->getFxDag()->getTerminalFxs()->removeFx(fx);
  }
  notifyCollapsed(ctx);

  TUndoManager::manager()->add(
      new CollapseFxUndo(std::move(before), others, fxConnections, ctx));
  return true;
}

//=============================================================================
// explode
//-----------------------------------------------------------------------------

bool TSubsheetCmd::doesExplodeRemoveColumn(int row, int col,
                                           const TXsheetCmdContext &ctx) {
  TXsheet *xsh               = ctx.xsheet->getXsheet();
  TXshChildLevel *childLevel = xsh->getCell(row, col).getChildLevel();
  int from, to;
  return childLevel && mustRemoveColumn(from, to, childLevel, xsh, col, row);
}

//-----------------------------------------------------------------------------

bool TSubsheetCmd::explode(int row, int col, bool withParents,
                           const TXsheetCmdContext &ctx) {
  TXsheet *xsh        = ctx.xsheet->getXsheet();
  const TXshCell cell = xsh->getCell(row, col);
  // the cell keeps the level while its column goes
  TXshChildLevel *childLevel = cell.getChildLevel();
  if (!childLevel) return false;

  // The column goes if it has cells of this sub-xsheet only; otherwise these
  // cells do.
  int from, to;
  const bool removeColumn =
      mustRemoveColumn(from, to, childLevel, xsh, col, row);

  // Collect column stage object information
  TStageObjectId colId    = TStageObjectId::ColumnId(col);
  TStageObjectId parentId = xsh->getStageObjectParent(colId);
  TStageObject *obj = xsh->getStageObjectTree()->getStageObject(colId, false);
  assert(obj);

  const GroupData objGroupData(obj->groupIds(), obj->groupNames(),
                               obj->getEditingGroupId());

  // Collect column fx information
  TFx *columnFx       = xsh->getColumn(col)->getFx();
  TFxAttributes *attr = columnFx->getAttributes();

  GroupData fxGroupData(attr->groupIds(), attr->groupNames(),
                        attr->getEditingGroupId());
  // the groups inside the one that is open are not
  while (!fxGroupData.m_groupIds.empty() && fxGroupData.m_editingGroup >= 0 &&
         fxGroupData.m_groupIds[0] != fxGroupData.m_editingGroup) {
    fxGroupData.m_groupIds.erase(fxGroupData.m_groupIds.begin());
    fxGroupData.m_groupNames.erase(fxGroupData.m_groupNames.begin());
  }

  std::set<TOutputFx *> oldOutFxs;
  for (int i = 0; i < xsh->getFxDag()->getOutputFxCount(); i++)
    oldOutFxs.insert(xsh->getFxDag()->getOutputFx(i));

  std::set<TFx *> oldInternalFxs;
  xsh->getFxDag()->getInternalFxs()->getFxs(oldInternalFxs);

  std::vector<TFxPort *> outPorts;
  std::vector<TStageObject *> pegObjects;
  std::map<TStageObjectSpline *, TStageObjectSpline *> splines;

  const TPointD fxSubPos    = attr->getDagNodePos();
  const TPointD stageSubPos = obj->getDagNodePos();

  if (removeColumn) {
    for (int i = 0; i < columnFx->getOutputConnectionCount(); i++)
      outPorts.push_back(columnFx->getOutputConnection(i));

    const bool wasLinkedToXsheet =
        xsh->getFxDag()->getTerminalFxs()->containsFx(columnFx);

    // Collect data for undo
    std::unique_ptr<StageObjectsDataCore> oldData(new StageObjectsDataCore);
    oldData->storeColumns({col}, xsh, 0);
    oldData->storeColumnFxs({col}, xsh, 0);

    std::map<TFx *, std::vector<TFxPort *>> columnOutputConnections;
    getColumnOutputConnections(xsh, {col}, columnOutputConnections);

    xsh->removeColumn(col);
    // The parent may be a column on the right of the removed one: it has
    // moved
    if (parentId.isColumn() && parentId.getIndex() > col)
      parentId = TStageObjectId::ColumnId(parentId.getIndex() - 1);

    const std::set<int> newColumns =
        ::explode(ctx, xsh, childLevel->getXsheet(), col, parentId,
                  objGroupData, stageSubPos, fxGroupData, fxSubPos, pegObjects,
                  splines, outPorts, !withParents, wasLinkedToXsheet);

    // and for redo
    std::unique_ptr<StageObjectsDataCore> newData(new StageObjectsDataCore);
    newData->storeColumns(newColumns, xsh, 0);
    newData->storeColumnFxs(newColumns, xsh, 0);

    const std::vector<TFxPort *> &ports =
        columnOutputConnections.begin()->second;
    TFx *root = ports.empty() ? nullptr : ports.front()->getFx();

    TUndoManager::manager()->add(new ExplodeChildUndoRemovingColumn(
        newColumns, col, oldData.release(), newData.release(),
        columnOutputConnections, pegObjects, splines, oldInternalFxs, oldOutFxs,
        root, objGroupData.m_groupIds, objGroupData.m_groupNames, ctx));
  } else {
    // outPorts stay empty: the exploded fxs are connected to the xsheet node

    // Collect information for undo
    std::unique_ptr<TCellDataCore> cellData(new TCellDataCore);
    cellData->setCells(xsh, from, col, to, col);

    xsh->clearCells(from, col, to - from + 1);

    const std::set<int> newColumns = ::explode(
        ctx, xsh, childLevel->getXsheet(), col + 1, parentId, objGroupData,
        stageSubPos + TPointD(10, 10), fxGroupData, fxSubPos + TPointD(10, 10),
        pegObjects, splines, outPorts, !withParents, true);

    std::unique_ptr<StageObjectsDataCore> newData(new StageObjectsDataCore);
    newData->storeColumns(newColumns, xsh, 0);
    newData->storeColumnFxs(newColumns, xsh, 0);

    TUndoManager::manager()->add(new ExplodeChildUndoWithoutRemovingColumn(
        newColumns, col, from, to, cellData.release(), newData.release(),
        pegObjects, splines, oldInternalFxs, oldOutFxs, objGroupData.m_groupIds,
        objGroupData.m_groupNames, ctx));
  }

  ctx.xsheet->notifyXsheetChanged();
  return true;
}
