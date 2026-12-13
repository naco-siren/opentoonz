#include "toonzqt/stageobjectsdata.h"

//------------------------------------------------------------------------------

StageObjectsData::StageObjectsData() {}

//------------------------------------------------------------------------------

StageObjectsData::~StageObjectsData() {}

//------------------------------------------------------------------------------

StageObjectsData *StageObjectsData::clone() const {
  StageObjectsData *data = new StageObjectsData();
  cloneTo(*data);
  return data;
}

//------------------------------------------------------------------------------

std::vector<TStageObjectId> StageObjectsData::restoreObjects(
    std::set<int> &columnIndices, std::list<int> &restoredSpline, TXsheet *xsh,
    int fxFlags, QMap<TStageObjectId, TStageObjectId> &idTable,
    QMap<TFx *, TFx *> &fxTable, const TPointD &pos) const {
  std::map<TStageObjectId, TStageObjectId> ids = idTable.toStdMap();
  std::map<TFx *, TFx *> fxs                   = fxTable.toStdMap();
  std::vector<TStageObjectId> restoredIds      = restoreObjects(
      columnIndices, restoredSpline, xsh, fxFlags, ids, fxs, pos);
  idTable = QMap<TStageObjectId, TStageObjectId>(ids);
  fxTable = QMap<TFx *, TFx *>(fxs);
  return restoredIds;
}
