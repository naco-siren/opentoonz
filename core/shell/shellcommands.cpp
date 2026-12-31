#include "shell/shellcommands.h"

#include "shell/shellcellselection.h"

#include "toonz/tcommandtable.h"
#include "toonz/tselectionhandlecore.h"
#include "toonz/txshleveltypes.h"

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

typedef TCmdResult (*OnLayers)(ShellLayers &);

const std::map<std::string, OnLayers> &onLayers() {
  typedef ShellLayers L;
  static const std::map<std::string, OnLayers> commands = {
      {"MI_Clear", [](L &l) { return l.remove(); }}};
  return commands;
}

const std::map<std::string, int> &newLayers() {
  static const std::map<std::string, int> types = {
      {"MI_NewVectorLevel", PLI_XSHLEVEL},
      {"MI_NewToonzRasterLevel", TZP_XSHLEVEL},
      {"MI_NewRasterLevel", OVL_XSHLEVEL}};
  return types;
}

}  // namespace

bool ShellCommands::isEnabled(const std::string &id) const {
  if (newLayers().count(id))
    return m_app.getCurrentXsheet()->getXsheet() &&
           m_app.getCurrentFrame()->isEditingScene();
  if (m_app.getCellSelection()->isCurrent())
    return onCells().count(id) && !m_timeline.selection().isEmpty();
  if (m_app.getColumnSelection()->isCurrent())
    return onLayers().count(id) && !m_layers.selection().empty();
  return m_app.getCurrentSelection()->isCommandEnabled(id);
}

TCmdResult ShellCommands::execute(const std::string &id) {
  if (!isEnabled(id) || m_app.getCurrentTool()->isToolBusy())
    return TCmdResult::nothing();
  const auto type = newLayers().find(id);
  if (type != newLayers().end()) return m_layers.add(type->second);
  if (m_app.getCellSelection()->isCurrent())
    return onCells().at(id)(m_timeline);
  if (m_app.getColumnSelection()->isCurrent())
    return onLayers().at(id)(m_layers);
  TCommandTable::instance()->execute(id.c_str());
  return TCmdResult::ok();
}
