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

// Known issue 120: each fx a plugin made added the plugin's pages to the ones
// it had already (ui_pages_ of plugininfo), and the settings window showed
// them once for every fx made so far. Now every fx shows them once, then the
// page about the plugin, however many fxs were made.
TEST_F(PluginHost, ParameterPages) {
  std::string s;
  for (const char *id : kIds) {
    TFxP fx = create(id);
    ASSERT_TRUE(fx) << id;
    const std::vector<std::string> first = pages(fx.getPointer());
    fx = create(id);
    fx = create(id);
    const std::vector<std::string> third = pages(fx.getPointer());
    EXPECT_EQ(first, third) << id;
    ASSERT_GT(third.size(), 1u) << id;
    s += "--- " + std::string(id) + "\n";
    for (size_t i = 0; i + 1 < third.size(); ++i) s += "page\n" + third[i];
    s += "the last page\n" + third.back();
  }
  nexttoonz_test::expectPinnedText("plugins", "pages", s);
}
