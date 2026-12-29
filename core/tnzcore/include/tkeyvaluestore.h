#pragma once

#ifndef TKEYVALUESTORE_INCLUDED
#define TKEYVALUESTORE_INCLUDED

#include "tfilepath.h"
#include "tgeometry.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! A settings file the core reads and writes without knowing its format
//! (doc/nexttoonz_core_noqt.md, step 6b and Q4). The desktop opens it as the
//! QSettings INI file it always was (tkeyvaluestore_qt.cpp), so that the
//! file stays the same byte for byte; a program can inject another store.
//!
//! Keys are UTF-8 and follow QSettings' conventions one to one, so that a
//! key names the same entry of the file whichever store reads it:
//!   - "key" is a key of the file's [General] section;
//!   - "group/key" is key "key" of group "group" (the INI section
//!     [group]); groups nest as "a/b/key";
//!   - an array "name" written by QSettings::beginWriteArray is
//!     "name/size" (its length) and "name/1/key", "name/2/key"... (one
//!     entry per element, counted from 1).
//!
//! Values are strings (all SystemVar.ini holds) and, since step 15, the
//! typed values Preferences reads and writes. Each typed method does what
//! the QSettings call it names does, so that the desktop's file stays the
//! same byte for byte: QSettings writes an int, a double, a size and a map
//! each in its own way, and reads back from a file only text, sizes and
//! maps. Bools and colours are written as text by their users ("1"/"0",
//! "r g b a").
class DVAPI TKeyValueStore {
public:
  //! The kinds of value canConvert() asks about.
  enum class ValueType { Bool, Int, Double, String, Size, StringMap };

  //! A map of strings. A value can be no string at all (std::nullopt): Qt's
  //! null QString, which QSettings writes apart from an empty one (a value
  //! read from a map that was not text, a path field left empty).
  typedef std::map<std::wstring, std::optional<std::wstring>> StringMap;

  virtual ~TKeyValueStore();

  //! The file's text is UTF-8, letters as they are, and not escaped
  //! (QSettings::setIniCodec("UTF-8")); called before anything is read.
  virtual void useUtf8() {}

  //! Whether the key has a value.
  virtual bool contains(const std::string &key) const = 0;

  //! The key's value as a string, or defaultValue when it has none (as
  //! QSettings::value(key, defaultValue).toString()).
  virtual std::wstring stringValue(
      const std::string &key, const std::wstring &defaultValue = L"") const = 0;

  //! Sets the key's value to a string.
  virtual void setStringValue(const std::string &key,
                              const std::wstring &value) = 0;

  //! Whether the key's value can be read as the type
  //! (QVariant::canConvert on QSettings::value(key)): text, as values read
  //! from a file are, can be read as a bool, an int, a double or a string;
  //! a size or a map only if it was written as one. False when the key has
  //! no value.
  virtual bool canConvert(const std::string &key, ValueType type) const = 0;

  //! The key's value as a bool, an int, a double, or defaultValue when it
  //! has none: QSettings::value(key, defaultValue).toBool(), .toInt(),
  //! .toDouble(). Text that is not one gives false or 0 ("false", "0" and
  //! "" are false, any other text true; "1.5" is not an int).
  virtual bool boolValue(const std::string &key, bool defaultValue) const = 0;
  virtual int intValue(const std::string &key, int defaultValue) const = 0;
  virtual double doubleValue(const std::string &key,
                             double defaultValue) const = 0;

  //! The key's value as a size (QSettings::value(key, size).toSize()).
  virtual TDimension sizeValue(const std::string &key,
                               const TDimension &defaultValue) const = 0;

  //! The key's value as a map of strings: QSettings::value(key).toMap(),
  //! each value read with toString() (std::nullopt where that is a null
  //! QString). Empty when the key has no value or it is not a map.
  virtual StringMap stringMapValue(const std::string &key) const = 0;

  //! Set the key's value to an int, a double, a size, a map of strings
  //! (QSettings::setValue with an int, a double, a QSize, a QVariantMap of
  //! QStrings).
  virtual void setIntValue(const std::string &key, int value)          = 0;
  virtual void setDoubleValue(const std::string &key, double value)    = 0;
  virtual void setSizeValue(const std::string &key,
                            const TDimension &value)                   = 0;
  virtual void setStringMapValue(const std::string &key,
                                 const StringMap &value) = 0;

  //! Removes the key and every key under it, an array or a group included
  //! (QSettings::remove).
  virtual void remove(const std::string &key) = 0;

  //! Whether there is a group (an INI section, an array) of that name:
  //! "name" at the top, "a/name" inside group "a" (QSettings::childGroups()
  //! inside the parent group contains "name").
  virtual bool containsGroup(const std::string &group) const = 0;
  //! Every key with a value, groups' keys as "group/key"
  //! (QSettings::allKeys; step 17e: the studio palettes' table).
  virtual std::vector<std::string> allKeys() const = 0;

  //! Writes what was set to the file (QSettings::sync). The store also
  //! writes it when it is destroyed.
  virtual void sync() = 0;

  //------------------------------------------------------------------

  typedef std::unique_ptr<TKeyValueStore> (*Factory)(const TFilePath &path);

  //! Opens the settings file at the path through the current factory.
  static std::unique_ptr<TKeyValueStore> open(const TFilePath &path);
  //! A store that holds nothing and writes nothing, whatever the factory
  //! (the preferences when there is no stuff folder, known issue 30).
  static std::unique_ptr<TKeyValueStore> empty();
  //! The settings file at the path, read and written without Qt as QSettings
  //! does (tkeyvaluestore_ini.cpp): a factory, for a program that has no Qt
  //! and keeps settings.
  static std::unique_ptr<TKeyValueStore> openIni(const TFilePath &path);

  //! The one place where the stores come from: sets the factory open()
  //! uses and returns the one it replaces; nullptr restores the core's own,
  //! which holds nothing and writes nothing. The desktop's is the QSettings
  //! store (tnzqt).
  static Factory setFactory(Factory factory);
};

#endif
