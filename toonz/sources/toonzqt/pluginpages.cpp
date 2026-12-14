#include "toonzqt/pluginpages.h"

#include "fxplugins/pluginhost.h"
#include "toonzqt/fxsettings.h"

#include <QLabel>
#include <QString>
#include <QTreeWidgetItem>

std::map<std::string, QTreeWidgetItem *> createPluginMenuItems(
    const std::function<void(QTreeWidgetItem *)> &l1_handler,
    const std::function<void(QTreeWidgetItem *)> &l2_handler) {
  std::map<std::string, QTreeWidgetItem *> vendors;
  for (auto &plugin : pluginTable()) {
    const PluginDescription &desc = *plugin.second->desc_;
    if (vendors.count(desc.vendor_) == 0) {
      auto vendor =
          new QTreeWidgetItem((QTreeWidget *)NULL,
                              QStringList(QString::fromStdString(desc.vendor_)));
      vendors.insert(std::make_pair(desc.vendor_, vendor));
      l1_handler(vendor);
    }

    auto vendor = vendors[desc.vendor_];
    auto item   = new QTreeWidgetItem(
        (QTreeWidget *)NULL, QStringList(QString::fromStdString(desc.name_)));
    item->setData(0, Qt::UserRole,
                  QVariant("_plg_" + QString::fromStdString(desc.id_)));
    l2_handler(item);
    vendor->addChild(item);
  }
  return vendors;
}

void buildPluginPages(RasterFxPluginHost *fx, ParamsPageSet *pages) {
  const PluginInformation *pi = fx->getPluginInformation();
  for (const PluginParamPage &params : pi->ui_pages_) {
    ParamsPage *page = pages->createParamsPage();
    for (const PluginParamPage::Group &group : params.groups_) {
      page->beginGroup(group.name_.c_str());
      for (const std::string &name : group.params_)
        page->addWidget(page->newParamField(fx, name.c_str()));
      page->endGroup();
    }
    pages->addParamsPage(page, params.name_.c_str());
    page->setPageSpace();
  }

  auto aboutpage                = pages->createParamsPage();
  const PluginDescription &desc = *pi->desc_;

  /* FIXME: fxsettings does various measurements, so the usable layout/widgets
     may be limited. However, for some reason only the last widget appears. */
  aboutpage->beginGroup("Name");
  aboutpage->addWidget(new QLabel(desc.name_.c_str(), aboutpage));
  aboutpage->endGroup();
  aboutpage->beginGroup("Vendor");
  aboutpage->addWidget(new QLabel(desc.vendor_.c_str(), aboutpage));
  aboutpage->endGroup();
  aboutpage->beginGroup("Version");
  auto version = QString::fromStdString(std::to_string(desc.plugin_ver_.major)) +
                 "." +
                 QString::fromStdString(std::to_string(desc.plugin_ver_.minor));
  aboutpage->addWidget(new QLabel(version, aboutpage));
  aboutpage->endGroup();
  aboutpage->beginGroup("Note");
  aboutpage->addWidget(new QLabel(desc.note_.c_str()), aboutpage);
  aboutpage->endGroup();
  pages->addParamsPage(aboutpage, "Version");
  aboutpage->setPageSpace();
}
