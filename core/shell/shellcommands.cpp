#include "shell/shellcommands.h"

#include "shell/shellcellselection.h"

#include "toonz/tcommandtable.h"
#include "toonz/tselectionhandlecore.h"

#include <map>

namespace {

typedef TCmdResult (*OnCells)(ShellTimeline &);

const std::map<std::string, OnCells> &onCells() {
  typedef ShellTimeline T;
  static const std::map<std::string, OnCells> commands = {
      {"MI_Cut", [](T &t) { return t.cut(); }},
      {"MI_Copy", [](T &t) { return t.copy(); }},
      {"MI_Paste", [](T &t) { return t.paste(); }},
      {"MI_Clear", [](T &t) { return t.remove(); }},
      {"MI_Insert", [](T &t) { return t.insertEmpty(); }},
      {"MI_Duplicate", [](T &t) { return t.duplicate(); }},
      {"MI_CreateBlankDrawing", [](T &t) { return t.addBlank(); }},
      {"MI_Reframe1", [](T &t) { return t.hold(1); }},
      {"MI_Reframe2", [](T &t) { return t.hold(2); }},
      {"MI_Reframe3", [](T &t) { return t.hold(3); }},
      {"MI_Reframe4", [](T &t) { return t.hold(4); }},
      {"MI_IncreaseStep", [](T &t) { return t.holdLonger(); }},
      {"MI_DecreaseStep", [](T &t) { return t.holdShorter(); }}};
  return commands;
}

}  // namespace

bool ShellCommands::isEnabled(const std::string &id) const {
  if (m_app.getCellSelection()->isCurrent())
    return onCells().count(id) && !m_timeline.selection().isEmpty();
  return m_app.getCurrentSelection()->isCommandEnabled(id);
}

TCmdResult ShellCommands::execute(const std::string &id) {
  if (!isEnabled(id) || m_app.getCurrentTool()->isToolBusy())
    return TCmdResult::nothing();
  if (m_app.getCellSelection()->isCurrent())
    return onCells().at(id)(m_timeline);
  TCommandTable::instance()->execute(id.c_str());
  return TCmdResult::ok();
}
