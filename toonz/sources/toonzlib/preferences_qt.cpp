// The interface's view of Preferences in Qt types (step 15c of
// doc/nexttoonz_core_noqt.md): the members of preferences.h that take or
// give Qt types, the items as the preferences popup shows them, the style
// sheet, and the level formats' matching with QRegularExpression. Only the
// build with Qt compiles this file (the way of step 4); the data are in
// preferences.cpp.

#include "toonz/preferences.h"
#include "toonz/preferencesitem.h"

#include "tenv.h"

#include <QColor>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QVariant>
#include <QVariantMap>

namespace {

QString qs(const std::wstring &s) { return QString::fromStdWString(s); }

QStringList qsList(const std::vector<std::wstring> &list) {
  QStringList out;
  for (const std::wstring &s : list) out.append(qs(s));
  return out;
}

QMetaType::Type metaType(PreferencesItemType type) {
  switch (type) {
  case PreferencesItemType::Bool: return QMetaType::Bool;
  case PreferencesItemType::Int: return QMetaType::Int;
  case PreferencesItemType::Double: return QMetaType::Double;
  case PreferencesItemType::String: return QMetaType::QString;
  case PreferencesItemType::Color: return QMetaType::QColor;
  case PreferencesItemType::Size: return QMetaType::QSize;
  case PreferencesItemType::StringMap: return QMetaType::QVariantMap;
  }
  return QMetaType::UnknownType;
}

// a value of the item's type, as a QVariant of the type Preferences held
QVariant toVariant(const PreferencesValue &value) {
  if (auto b = std::get_if<bool>(&value)) return *b;
  if (auto i = std::get_if<int>(&value)) return *i;
  if (auto d = std::get_if<double>(&value)) return *d;
  if (auto s = std::get_if<std::wstring>(&value)) return qs(*s);
  if (auto c = std::get_if<TPixel32>(&value))
    return QColor(c->r, c->g, c->b, c->m);
  if (auto d = std::get_if<TDimension>(&value)) return QSize(d->lx, d->ly);
  if (auto m = std::get_if<PreferencesStringMap>(&value)) {
    QVariantMap map;
    for (const auto &entry : *m)
      map.insert(qs(entry.first),
                 entry.second ? qs(*entry.second) : QString());
    return map;
  }
  return QVariant();
}

}  // namespace

// --- the level formats' matching, as before step 15c ----------------------

bool levelFormatMatchesWithQt(const std::wstring &pattern,
                              const std::wstring &path) {
  const QRegularExpression re(qs(pattern),
                              QRegularExpression::CaseInsensitiveOption);
  const QString subject           = qs(path);
  const QRegularExpressionMatch m = re.match(subject);
  return m.hasMatch() && m.capturedLength(0) == subject.length();
}

// --- the items ------------------------------------------------------------

PreferencesItem Preferences::getItem(const PreferencesItemId id) const {
  const Item &i = item(id);
  PreferencesItem view;
  view.idString = QString::fromStdString(i.idString);
  view.type     = metaType(i.type);
  view.value    = i.hasText ? QVariant(qs(i.text)) : toVariant(i.value);
  view.min      = toVariant(i.min);
  view.max      = toVariant(i.max);
  return view;
}

QString Preferences::getStringValue(const PreferencesItemId id) const {
  return qs(getStringValueW(id));
}

// The value written as it is given (text as text, an int as an int...) and
// read as the item's type with QVariant's conversions, as Preferences did
// with the QVariant before step 15c.
void Preferences::setValue(const PreferencesItemId id, const QVariant &value,
                           bool saveToFile) {
  switch (getItemType(id)) {
  case PreferencesItemType::Bool:
    setItemValue(id, value.toBool(), nullptr, saveToFile);
    break;
  case PreferencesItemType::Int:
    if (value.userType() == QMetaType::Int)
      setItemValue(id, value.toInt(), nullptr, saveToFile);
    else {
      const std::wstring text = value.toString().toStdWString();
      setItemValue(id, value.toInt(), &text, saveToFile);
    }
    break;
  case PreferencesItemType::Double:
    if (value.userType() == QMetaType::Double)
      setItemValue(id, value.toDouble(), nullptr, saveToFile);
    else {
      const std::wstring text = value.toString().toStdWString();
      setItemValue(id, value.toDouble(), &text, saveToFile);
    }
    break;
  case PreferencesItemType::String:
    setItemValue(id, value.toString().toStdWString(), nullptr, saveToFile);
    break;
  case PreferencesItemType::Color: {
    const QColor c = value.value<QColor>();
    setItemValue(id, TPixel32(c.red(), c.green(), c.blue(), c.alpha()),
                 nullptr, saveToFile);
  } break;
  case PreferencesItemType::Size: {
    const QSize s = value.toSize();
    setItemValue(id, TDimension(s.width(), s.height()), nullptr, saveToFile);
  } break;
  case PreferencesItemType::StringMap: {
    PreferencesStringMap map;
    const QVariantMap q = value.toMap();
    for (auto it = q.begin(); it != q.end(); ++it) {
      const QString v = it.value().toString();
      map[it.key().toStdWString()] =
          v.isNull() ? std::optional<std::wstring>()
                     : std::optional<std::wstring>(v.toStdWString());
    }
    setItemValue(id, map, nullptr, saveToFile);
  } break;
  }
}

void Preferences::setValue(const PreferencesItemId id, const QString &value,
                           bool saveToFile) {
  setValue(id, QVariant(value), saveToFile);
}

void Preferences::setValue(const PreferencesItemId id, const QColor &value,
                           bool saveToFile) {
  setValue(id, QVariant(value), saveToFile);
}

void Preferences::setValue(const PreferencesItemId id, const QSize &value,
                           bool saveToFile) {
  setValue(id, QVariant(value), saveToFile);
}

// --- the getters of strings and lists ------------------------------------

QString Preferences::getCustomProjectRoot() {
  return getStringValue(customProjectRoot);
}
QString Preferences::getAdditionalStyleSheet() const {
  return getStringValue(additionalStyleSheet);
}
QString Preferences::getOldUnits() const { return getStringValue(oldUnits); }
QString Preferences::getOldCameraUnits() const {
  return getStringValue(oldCameraUnits);
}
QString Preferences::getUnits() const { return getStringValue(linearUnits); }
QString Preferences::getCameraUnits() const {
  return getStringValue(cameraUnits);
}
QString Preferences::getCurrentRoomChoice() const {
  return getStringValue(CurrentRoomChoice);
}
QString Preferences::getInterfaceFont() { return getStringValue(interfaceFont); }
QString Preferences::getInterfaceFontStyle() {
  return getStringValue(interfaceFontStyle);
}
QString Preferences::getFfmpegPath() const { return getStringValue(ffmpegPath); }
QString Preferences::getFastRenderPath() const {
  return getStringValue(fastRenderPath);
}
QString Preferences::getRhubarbPath() const {
  return getStringValue(rhubarbPath);
}
QString Preferences::getDefRasterFormat() const {
  return getStringValue(DefRasterFormat);
}
QString Preferences::getDefAssistantType() const {
  return getStringValue(DefAssistantType);
}
QString Preferences::getCursorBrushType() const {
  return getStringValue(cursorBrushType);
}
QString Preferences::getCursorBrushStyle() const {
  return getStringValue(cursorBrushStyle);
}
QString Preferences::getDefaultStartupTool() const {
  return getStringValue(defaultStartupTool);
}
QString Preferences::getDefaultNewSceneTool() const {
  return getStringValue(defaultNewSceneTool);
}
QString Preferences::getXsheetLayoutPreference() const {
  return getStringValue(xsheetLayoutPreference);
}
QString Preferences::getLoadedXsheetLayout() const {
  return getStringValue(xsheetLayoutPreference);
}
QString Preferences::getShortcutPreset() {
  return getStringValue(shortcutPreset);
}

QStringList Preferences::getStyleSheetList() const {
  return qsList(m_styleSheetList);
}
QStringList Preferences::getLanguageList() const {
  return qsList(m_languageList);
}
QMap<int, QString> Preferences::getRoomMap() const {
  QMap<int, QString> rooms;
  for (const auto &entry : m_roomMaps) rooms.insert(entry.first, qs(entry.second));
  return rooms;
}

QString Preferences::getCurrentLanguage() const {
  return qs(getCurrentLanguageW());
}

void Preferences::setColorCalibrationLutPath(QString monitorName,
                                             QString path) {
  // a null path (a field left empty) stays a null string in the file
  PreferencesStringMap lutPathMap = getStringMapValue(colorCalibrationLutPaths);
  lutPathMap[monitorName.toStdWString()] =
      path.isNull() ? std::optional<std::wstring>()
                    : std::optional<std::wstring>(path.toStdWString());
  setItemValue(colorCalibrationLutPaths, lutPathMap, nullptr, true);
}

QString Preferences::getColorCalibrationLutPath(QString &monitorName) const {
  return qs(getColorCalibrationLutPathW(monitorName.toStdWString()));
}

// --- the style sheet ------------------------------------------------------

QString Preferences::getCurrentStyleSheet() const {
  QString currentStyleSheetName = getStringValue(CurrentStyleSheetName);
  if (currentStyleSheetName.isEmpty()) return QString();

  TFilePath path(TEnv::getConfigDir() + "qss");
  QString string = currentStyleSheetName + QString("/") +
                   currentStyleSheetName + QString(".qss");
  QString styleSheetPath = path.getQString() + "/" + string;

  QString styleSheetStr;

  // Always read the main stylesheet from the file
  QFile f(styleSheetPath);
  if (f.open(QFile::ReadOnly | QFile::Text)) {
    QTextStream ts(&f);
    styleSheetStr = ts.readAll();
  }

  // Append additional stylesheet if provided
  QString additionalSheetStr = getStringValue(additionalStyleSheet);
  if (!additionalSheetStr.isEmpty()) {
    styleSheetStr += additionalSheetStr;
  }

  // Fix relative paths in stylesheets
  QString currentStyleFolderPath =
      path.getQString().replace("\\", "/") + "/" + currentStyleSheetName;

  styleSheetStr.replace(QRegularExpression("url\\(['\"]([^'\"]+)['\"]\\)"),
                        "url(\"" + currentStyleFolderPath + QString("/\\1\")"));

  return styleSheetStr;
}
