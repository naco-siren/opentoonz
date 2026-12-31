#include "shell/shellcolumnselection.h"

#include "toonz/tselectionhandlecore.h"

void ShellColumnSelection::select(const std::set<int> &columns) {
  if (m_columns == columns) return;
  m_columns = columns;
  if (isCurrent()) TSelectionHandleCore::getCurrent()->notifySelectionChanged();
}
