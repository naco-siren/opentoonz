#pragma once

#ifndef PEGBARCMD_INCLUDED
#define PEGBARCMD_INCLUDED

#include "tcommon.h"
#include "tgeometry.h"

#include <list>
#include <utility>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TStageObjectId;
class TXsheetHandleCore;
class TObjectHandleCore;
class TColumnHandleCore;
class TFxHandleCore;
class TStageObjectSpline;
class TStageObject;

namespace TStageObjectCmd {

DVAPI void rename(const TStageObjectId &id, std::string name,
                  TXsheetHandleCore *xshHandle);
DVAPI void resetOffset(const TStageObjectId &id, TXsheetHandleCore *xshHandle);
DVAPI void resetCenterAndOffset(const TStageObjectId &id,
                                TXsheetHandleCore *xshHandle);
DVAPI void resetPosition(const TStageObjectId &id, TXsheetHandleCore *xshHandle);
DVAPI void setHandle(const TStageObjectId &id, std::string handle,
                     TXsheetHandleCore *xshHandle);
DVAPI void setParentHandle(const std::vector<TStageObjectId> &ids,
                           std::string handle, TXsheetHandleCore *xshHandle);
DVAPI void setParent(const TStageObjectId &id, TStageObjectId parentId,
                     std::string parentHandle, TXsheetHandleCore *xshHandle,
                     bool doUndo = true);
DVAPI void setSplineParent(TStageObjectSpline *spline, TStageObject *parentObj,
                           TXsheetHandleCore *xshHandle);

DVAPI void addNewCamera(TXsheetHandleCore *xshHandle, TObjectHandleCore *objHandle,
                        const TPointD &initialPos = TPointD());
DVAPI void addNewPegbar(TXsheetHandleCore *xshHandle, TObjectHandleCore *objHandle,
                        const TPointD &initialPos = TPointD());
DVAPI void setAsActiveCamera(TXsheetHandleCore *xshHandle,
                             TObjectHandleCore *objHandle);
DVAPI void addNewSpline(TXsheetHandleCore *xshHandle, TObjectHandleCore *objHandle,
                        TColumnHandleCore *colHandle,
                        const TPointD &initialPos = TPointD());
DVAPI void deleteSelection(
    const std::vector<TStageObjectId> &objIds,
    const std::list<std::pair<TStageObjectId, TStageObjectId>> &links,
    const std::list<int> &splineIds, TXsheetHandleCore *xshHandle,
    TObjectHandleCore *objHandle, TFxHandleCore *fxHandle, bool doUndo = true);
DVAPI void group(const std::vector<TStageObjectId> &ids, TXsheetHandleCore *xshHandle);
DVAPI void ungroup(int groupId, TXsheetHandleCore *xshHandle);
DVAPI void renameGroup(const std::vector<TStageObject *> &objs,
                       const std::wstring &name, bool fromEditor,
                       TXsheetHandleCore *xshHandle);
DVAPI void duplicateObject(const std::vector<TStageObjectId> &ids,
                           TXsheetHandleCore *xshHandle);
DVAPI void enableSplineAim(TStageObject *obj, int state,
                           TXsheetHandleCore *xshHandle);
DVAPI void enableSplineUppk(TStageObject *obj, bool toggled,
                            TXsheetHandleCore *xshHandle);
}

#endif
