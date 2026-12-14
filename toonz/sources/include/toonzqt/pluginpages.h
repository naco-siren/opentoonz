#pragma once

#ifndef PLUGINPAGES_H
#define PLUGINPAGES_H

// What third-party fx plugins look like in the interface: their entries in
// the Insert FX window and the pages of their settings. The plugins
// themselves are tnzfxplugins' (fxplugins/pluginhost.h).

#include <functional>
#include <map>
#include <string>

#include "tcommon.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ParamsPageSet;
class QTreeWidgetItem;
class RasterFxPluginHost;

// One item for each vendor, by the vendor's name, with the vendor's plugins
// as children; l1_handler is called with each vendor, l2_handler with each
// plugin. The caller owns the items.
DVAPI std::map<std::string, QTreeWidgetItem *> createPluginMenuItems(
    const std::function<void(QTreeWidgetItem *)> &l1_handler,
    const std::function<void(QTreeWidgetItem *)> &l2_handler);

// Adds the pages of the plugin's parameters and the one about the plugin.
DVAPI void buildPluginPages(RasterFxPluginHost *fx, ParamsPageSet *pages);

#endif
