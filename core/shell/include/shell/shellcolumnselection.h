#pragma once

#ifndef SHELLCOLUMNSELECTION_H
#define SHELLCOLUMNSELECTION_H

// The columns of the xsheet that are selected; the one of the Qt application
// (TColumnSelection, toonz/sources/toonz/columnselection.h) is this and the
// commands on them, which are ShellLayers' here.

#include "toonz/tselection.h"

#include <set>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI ShellColumnSelection final : public TSelection {
public:
  const std::set<int> &columns() const { return m_columns; }
  //! Whoever follows the current selection is told, if it is this one.
  void select(const std::set<int> &columns);

  bool isCurrent() const { return getCurrent() == this; }
  bool isEmpty() const override { return m_columns.empty(); }
  void selectNone() override { select(std::set<int>()); }

private:
  std::set<int> m_columns;
};

#endif
