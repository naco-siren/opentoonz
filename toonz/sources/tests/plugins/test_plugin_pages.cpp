// Third-party fx plugins in the interface (toonzqt/pluginpages.h): the entries
// of the Insert FX window and the pages of the settings. Pinned with the host
// as it was before step 21f of doc/nexttoonz_core_noqt.md.

#include "plugin_test_env.h"

#include "toonzqt/fxsettings.h"
#include "toonzqt/pluginpages.h"

#include <QGroupBox>
#include <QLabel>
#include <QTreeWidgetItem>

#include <sstream>
#include <vector>

namespace {

// The widgets of the parameter pages: tabs, groups, labels, fields
std::vector<std::string> pages(TFx *fx) {
  ParamsPageSet set;
  set.createControls(fx);
  std::vector<std::string> all;
  for (int i = 0; i < set.getParamsPageCount(); ++i) {
    ParamsPage *page = set.getParamsPage(i);
    std::ostringstream s;
    for (QGroupBox *group :
         page->findChildren<QGroupBox *>(QString(), Qt::FindDirectChildrenOnly))
      s << "  group '" << group->title().toStdString() << "'\n";
    for (QWidget *w : page->findChildren<QWidget *>()) {
      if (auto *label = qobject_cast<QLabel *>(w)) {
        if (label->objectName() == "FxSettingsLabel" ||
            label->parentWidget()->inherits("QGroupBox"))
          s << "  label '" << label->text().toStdString() << "' tip '"
            << label->toolTip().toStdString() << "'\n";
      } else if (w->inherits("ParamField"))
        s << "  field " << w->metaObject()->className() << "\n";
    }
    all.push_back(s.str());
  }
  return all;
}

}  // namespace

TEST_F(PluginHost, MenuEntriesByVendor) {
  std::ostringstream s;
  for (auto &vendor : createPluginMenuItems(
           [](QTreeWidgetItem *) {}, [](QTreeWidgetItem *) {})) {
    s << vendor.first << ": " << vendor.second->text(0).toStdString() << "\n";
    for (int i = 0; i < vendor.second->childCount(); ++i) {
      QTreeWidgetItem *item = vendor.second->child(i);
      s << "  " << item->text(0).toStdString() << " -> "
        << item->data(0, Qt::UserRole).toString().toStdString() << "\n";
    }
    delete vendor.second;
  }
  nexttoonz_test::expectPinnedText("plugins", "menu", s.str());
}

// Each fx a plugin makes adds the plugin's pages to the ones it has already
// (ui_pages_ of plugininfo): the settings window shows them once for every fx
// made so far, then the page about the plugin. The pages are pinned once, the
// repetition is checked here.
TEST_F(PluginHost, ParameterPages) {
  std::string s;
  for (const char *id : kIds) {
    TFxP fx = create(id);
    ASSERT_TRUE(fx) << id;
    const std::vector<std::string> before = pages(fx.getPointer());
    fx = create(id);
    const std::vector<std::string> after = pages(fx.getPointer());
    // the ones of one fx
    const size_t own = after.size() - before.size();
    ASSERT_GT(own, 0u) << id;
    ASSERT_EQ((after.size() - 1) % own, 0u) << id;
    for (size_t i = own; i + 1 < after.size(); ++i)
      EXPECT_EQ(after[i], after[i - own]) << id << " page " << i;
    s += "--- " + std::string(id) + "\n";
    for (size_t i = 0; i < own; ++i) s += "page\n" + after[i];
    s += "the last page\n" + after.back();
  }
  nexttoonz_test::expectPinnedText("plugins", "pages", s);
}
