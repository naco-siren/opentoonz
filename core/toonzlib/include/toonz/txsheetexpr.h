#pragma once

#ifndef XSHEETEXPR_INCLUDED
#define XSHEETEXPR_INCLUDED

#include "tgrammar.h"
#include "toonz/tstageobjectid.h"
#include <map>
#include <set>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================
// forward declarations
class TXsheet;
class TDoubleParam;
class TExpression;

DVAPI TSyntax::Grammar *createXsheetGrammar(TXsheet *xsh);
DVAPI bool dependsOn(TExpression &expr, TDoubleParam *possiblyDependentParam);
DVAPI bool dependsOn(TDoubleParam *param, TDoubleParam *possiblyDependentParam);
DVAPI void referenceParams(TExpression &expr, std::set<int> &columnIndices,
                           std::set<TDoubleParam *> &params);

//! What has another name now: an object, and an effect by its identifier in
//! small letters.
struct ExpressionNames {
  std::map<TStageObjectId, TStageObjectId> objects;
  std::map<std::string, std::string> fxs;

  bool empty() const { return objects.empty() && fxs.empty(); }
};

//! \p text with the new names, each found as the grammar finds it: in small
//! and in capital letters, with spaces before the period, with zeros before
//! the number. All else stays as it was typed.
DVAPI std::string renameReferences(const std::string &text,
                                   const ExpressionNames &names);

#endif  // XSHEETEXPR_INCLUDED
