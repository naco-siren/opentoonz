#pragma once

#ifndef PREFERENCESITEM_H
#define PREFERENCESITEM_H

// A preference item as the preferences popup shows it, in Qt types
// (Preferences::getItem, preferences_qt.cpp). The core keeps the items in
// its own types (preferences.h, step 15c of doc/nexttoonz_core_noqt.md).

#include "tcommon.h"

#include <QMetaType>
#include <QString>
#include <QVariant>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI PreferencesItem final {
public:
  QString idString;
  QMetaType::Type type = QMetaType::UnknownType;
  //! An int or double item read from the file is the text read (as
  //! Preferences always kept the QVariant it read or was given).
  QVariant value;
  QVariant min = 0;
  QVariant max = -1;
};

#endif
