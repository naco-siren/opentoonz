// The current selection, the commands it makes work and the clipboard, as the
// core has them for a program whose interface installs none of its own (route
// B of doc/nexttoonz_native_shell_tools.md). Not in the toonzlib tests of the
// build with Qt: toonzqt installs its own there.

#include <gtest/gtest.h>

#include "toonz/rasterimagedata.h"
#include "toonz/strokesdata.h"
#include "toonz/tclipboard.h"
#include "toonz/tcommandtable.h"
#include "toonz/tselection.h"
#include "toonz/tselectionhandlecore.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

class Counter final : public CommandHandlerInterface {
  int &m_runs;
  int *m_destroyed;

public:
  Counter(int &runs, int *destroyed = nullptr)
      : m_runs(runs), m_destroyed(destroyed) {}
  ~Counter() {
    if (m_destroyed) ++*m_destroyed;
  }
  void execute() override { ++m_runs; }
};

// An interface's table: keeps what it is told.
class Table final : public TCommandTable {
public:
  std::map<std::string, std::unique_ptr<CommandHandlerInterface>> handlers;
  std::map<std::string, std::wstring> texts;

  void setHandler(CommandId id, CommandHandlerInterface *handler) override {
    handlers[id].reset(handler);
  }
  void execute(CommandId id) override {
    auto it = handlers.find(id);
    if (it != handlers.end() && it->second) it->second->execute();
  }
  bool isChecked(CommandId) const override { return false; }
  void setChecked(CommandId, bool) override {}
  void setEnabled(CommandId, bool) override {}
  void setText(CommandId id, const std::wstring &text) override {
    texts[id] = text;
  }
};

struct Installed {
  Table table;
  Installed() { TCommandTable::install(&table); }
  ~Installed() { TCommandTable::install(nullptr); }
};

class Selection final : public TSelection {
public:
  int deleted = 0, emptied = 0;
  void remove() { ++deleted; }
  void enableCommands() override {
    enableCommand(this, "MI_Clear", &Selection::remove);
  }
  bool isEmpty() const override { return false; }
  void selectNone() override { ++emptied; }
  void nameIt(const std::string &id, const std::wstring &name) {
    m_alternativeCommandNames.push_back(std::make_pair(id, name));
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TEST(CommandTable, HandlersGivenBeforeTheInterfaceAreHandedOver) {
  int runs = 0, replaced = 0, destroyed = 0;
  TCommandTable *own = TCommandTable::instance();
  own->setHandler("T_One", new Counter(runs, &replaced));
  own->setHandler("T_One", new Counter(runs, &destroyed));
  EXPECT_EQ(1, replaced);
  own->execute("T_One");
  own->execute("T_Unknown");
  EXPECT_EQ(1, runs);
  {
    Installed installed;
    ASSERT_NE(own, TCommandTable::instance());
    TCommandTable::instance()->execute("T_One");
    EXPECT_EQ(2, runs);
    EXPECT_EQ(0, destroyed);
  }
  EXPECT_EQ(1, destroyed);
  TCommandTable::instance()->execute("T_One");  // gone with the interface
  EXPECT_EQ(2, runs);
}

TEST(CommandTable, ACheckMarkIsKept) {
  TCommandTable *own = TCommandTable::instance();
  EXPECT_FALSE(own->isChecked("T_Check"));
  own->setChecked("T_Check", true);
  EXPECT_TRUE(own->isChecked("T_Check"));
  own->setChecked("T_Check", false);
  EXPECT_FALSE(own->isChecked("T_Check"));
}

//-----------------------------------------------------------------------------

TEST(SelectionHandle, OnlyTheCurrentSelectionsCommandsWork) {
  Installed installed;
  TSelectionHandleCore *handle = TSelectionHandleCore::getCurrent();
  std::vector<std::pair<TSelection *, TSelection *>> switches;
  int changes = 0;
  int id      = handle->addListener([&](TSelectionHandleCore::Event event,
                                   TSelection *before, TSelection *now) {
    if (event == TSelectionHandleCore::Event::SelectionSwitched)
      switches.push_back(std::make_pair(before, now));
    else
      ++changes;
  });

  Selection first, second;
  first.nameIt("MI_Copy", L"Copy the first");
  first.makeCurrent();
  EXPECT_EQ(&first, TSelection::getCurrent());
  EXPECT_EQ(L"Copy the first", installed.table.texts["MI_Copy"]);
  installed.table.execute("MI_Clear");
  EXPECT_EQ(1, first.deleted);

  second.makeCurrent();
  EXPECT_EQ(1, first.emptied);
  EXPECT_EQ(L"", installed.table.texts["MI_Copy"]);
  installed.table.execute("MI_Clear");
  EXPECT_EQ(1, first.deleted);
  EXPECT_EQ(1, second.deleted);

  first.makeNotCurrent();  // is not
  EXPECT_EQ(&second, TSelection::getCurrent());
  handle->notifySelectionChanged();
  EXPECT_EQ(1, changes);

  second.makeNotCurrent();
  EXPECT_EQ(nullptr, TSelection::getCurrent());
  installed.table.execute("MI_Clear");
  EXPECT_EQ(1, second.deleted);

  typedef std::pair<TSelection *, TSelection *> Switch;
  ASSERT_EQ(3u, switches.size());
  EXPECT_EQ(Switch(nullptr, &first), switches[0]);
  EXPECT_EQ(Switch(&first, &second), switches[1]);
  EXPECT_EQ(Switch(&second, nullptr), switches[2]);
  handle->removeListener(id);
}

//-----------------------------------------------------------------------------

TEST(Clipboard, WhatIsPutIsThereUntilSomethingElseIs) {
  struct Data final : public TClipboardData {
    int value;
    Data(int v) : value(v) {}
    TClipboardData *clone() const override { return new Data(value); }
  };
  TClipboard *clipboard = TClipboard::instance();
  clipboard->setData(std::unique_ptr<TClipboardData>(new Data(1)));
  clipboard->setData(std::unique_ptr<TClipboardData>(new Data(2)));
  const Data *data = dynamic_cast<const Data *>(clipboard->data());
  ASSERT_TRUE(data);
  EXPECT_EQ(2, data->value);
  EXPECT_FALSE(clipboard->transferredStrokes());
  EXPECT_FALSE(clipboard->transferredDrawing());
  EXPECT_FALSE(clipboard->image());
  clipboard->setData(nullptr);
  EXPECT_EQ(nullptr, clipboard->data());
}
