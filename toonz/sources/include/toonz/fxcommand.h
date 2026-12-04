#pragma once

#ifndef FXCOMMAND_INCLUDED
#define FXCOMMAND_INCLUDED

// TnzCore includes
#include "tcommon.h"

// TnzBase includes
#include "tfx.h"

// TnzLib includes
#include "toonz/tapplication.h"
#include "toonz/txshcolumn.h"

#include <list>
#include <map>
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

//=================================================

//    Forward declarations

class TXsheetHandleCore;
class TFxHandleCore;
class TXsheet;
class TFx;
class TMacroFx;
class TXshColumn;

//=================================================

namespace TFxCommand {
class DVAPI Link {
public:
  TFxP m_inputFx, m_outputFx;
  int m_index;  //!< m_outputFx's input port index

  Link() : m_index(-1) {}
  Link(const TFxP &inputFx, const TFxP &outputFx, int index)
      : m_inputFx(inputFx), m_outputFx(outputFx), m_index(index) {}

  bool operator==(const Link &link) const {
    return m_inputFx == link.m_inputFx && m_outputFx == link.m_outputFx &&
           m_index == link.m_index;
  }

  bool operator!=(const Link &link) const { return !operator==(link); }
  bool operator<(const Link &link) const { return m_index < link.m_index; }
};

//======================================================================================

DVAPI void insertFx(TFx *newFx, const std::vector<TFxP> &fxs,
                    const std::vector<Link> &links, TApplication *app, int colunIndex,
                    int rowIndex);
DVAPI void addFx(TFx *newFx, const std::vector<TFxP> &fxs, TApplication *app,
                 int colunIndex, int rowIndex, bool attachSource = true);
DVAPI void replaceFx(TFx *newFx, const std::vector<TFxP> &fxs,
                     TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
// Reset animatable values at one frame without replacing the FX.
DVAPI void resetFxFrame(TFx *fx, TFx *defaults, int frame,
                        TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void duplicateFx(TFx *src, TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void unlinkFx(TFx *fx, TFxHandleCore *fxHandle, TXsheetHandleCore *xshHandle);
DVAPI void makeMacroFx(const std::vector<TFxP> &fxs, TApplication *app);
DVAPI void explodeMacroFx(TMacroFx *macroFx, TApplication *app);
DVAPI void createOutputFx(TXsheetHandleCore *xshHandle, TFx *currentFx);
DVAPI void makeOutputFxCurrent(TFx *fx, TXsheetHandleCore *xshHandle);
DVAPI void disconnectNodesFromXsheet(const std::list<TFxP> &fxs,
                                     TXsheetHandleCore *xshHandle);
DVAPI void disconnectFxs(const std::list<TFxP> &fxs, TXsheetHandleCore *xshHandle,
                         const std::vector<std::pair<TFxP, TPointD>> &fxPos);
DVAPI void connectFxs(const Link &link, const std::list<TFxP> &fxs,
                      TXsheetHandleCore *xshHandle,
                      const std::vector<std::pair<TFxP, TPointD>> &fxPos);
DVAPI void setParent(TFx *fx, TFx *parentFx, int parentFxPort,
                     TXsheetHandleCore *xshHandle);
DVAPI void connectNodesToXsheet(const std::list<TFxP> &fxs,
                                TXsheetHandleCore *xshHandle);
DVAPI void deleteSelection(const std::list<TFxP> &fxs,
                           const std::list<Link> &links,
                           const std::list<int> &columnIndexes,
                           TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void pasteFxs(const std::list<TFxP> &fxs,
                    const std::map<TFx *, int> &zeraryFxColumnSize,
                    const std::list<TXshColumnP> &columns, const TPointD &pos,
                    TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void insertPasteFxs(const Link &link, const std::list<TFxP> &fxs,
                          const std::map<TFx *, int> &zeraryFxColumnSize,
                          const std::list<TXshColumnP> &columns,
                          TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void addPasteFxs(TFx *inFx, const std::list<TFxP> &fxs,
                       const std::map<TFx *, int> &zeraryFxColumnSize,
                       const std::list<TXshColumnP> &columns,
                       TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void replacePasteFxs(TFx *inFx, const std::list<TFxP> &fxs,
                           const std::map<TFx *, int> &zeraryFxColumnSize,
                           const std::list<TXshColumnP> &columns,
                           TXsheetHandleCore *xshHandle, TFxHandleCore *fxHandle);
DVAPI void renameFx(TFx *fx, const std::wstring &newName,
                    TXsheetHandleCore *xshHandle);
DVAPI void groupFxs(const std::list<TFxP> &fxs, TXsheetHandleCore *xshHandle);
DVAPI void ungroupFxs(int groupId, TXsheetHandleCore *xshHandle);
DVAPI void renameGroup(const std::list<TFxP> &fxs, const std::wstring &name,
                       bool fromEditor, TXsheetHandleCore *xshHandle);

}  // namespace TFxCommand

#endif  // FXCOMMAND_INCLUDED
