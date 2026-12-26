#include "toonz/tcommandtable.h"

#include <map>
#include <memory>
#include <set>

namespace {

// Used until the interface installs its table, and by programs without one.
class DefaultTable final : public TCommandTable {
public:
  std::map<std::string, std::unique_ptr<CommandHandlerInterface>> m_handlers;
  std::set<std::string> m_checked;

  void setHandler(CommandId id, CommandHandlerInterface *handler) override {
    if (handler)
      m_handlers[id].reset(handler);
    else
      m_handlers.erase(id);
  }

  void execute(CommandId id) override {
    auto it = m_handlers.find(id);
    if (it != m_handlers.end()) it->second->execute();
  }

  bool isChecked(CommandId id) const override {
    return m_checked.count(id) > 0;
  }
  void setChecked(CommandId id, bool checked) override {
    if (checked)
      m_checked.insert(id);
    else
      m_checked.erase(id);
  }
  void setEnabled(CommandId, bool) override {}
  void setText(CommandId, const std::wstring &) override {}
};

DefaultTable &defaultTable() {
  static DefaultTable *table = new DefaultTable();  // never destroyed
  return *table;
}

TCommandTable *installedTable = nullptr;

}  // namespace

//-----------------------------------------------------------------------------

TCommandTable *TCommandTable::instance() {
  return installedTable ? installedTable : &defaultTable();
}

//-----------------------------------------------------------------------------

void TCommandTable::install(TCommandTable *table) {
  installedTable = table;
  if (!table) return;
  for (auto &handler : defaultTable().m_handlers)
    table->setHandler(handler.first.c_str(), handler.second.release());
  defaultTable().m_handlers.clear();
}
