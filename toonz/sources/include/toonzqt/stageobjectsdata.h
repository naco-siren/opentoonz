#pragma once

#ifndef STAGEOBJECT_DATA_H
#define STAGEOBJECT_DATA_H

// TnzLib includes
#include "toonz/stageobjectsdatacore.h"

// TnzQt includes
#include "toonzqt/dvmimedata.h"

// Qt includes
#include <QMap>

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//********************************************************************************
//    StageObjectsData  declaration
//********************************************************************************

//! StageObjectsData is the stage objects' relational data
//! (toonz/stageobjectsdatacore.h) as the clipboard has it.
class DVAPI StageObjectsData final : public DvMimeData,
                                     public StageObjectsDataCore {
public:
  StageObjectsData();
  ~StageObjectsData();

  //! Clones this object.
  //! \note Clones stored fxs, columns, etc. too.
  StageObjectsData *clone() const override;

  using StageObjectsDataCore::restoreObjects;

  //! The same with the tables the commands of the interface keep.
  std::vector<TStageObjectId> restoreObjects(
      std::set<int> &columnIndices, std::list<int> &restoredSplinIds,
      TXsheet *xsheet, int fxFlags,
      QMap<TStageObjectId, TStageObjectId> &idTable,
      QMap<TFx *, TFx *> &fxTable, const TPointD &pos = TConst::nowhere) const;
};

#endif  // STAGEOBJECT_DATA_H
