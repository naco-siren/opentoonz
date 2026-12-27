// The desktop's TKeyValueStore: the settings file is a QSettings INI file,
// read and written exactly as the code did before it went through the store
// (doc/nexttoonz_core_noqt.md, step 6b). The build without Qt leaves this
// file out.

#include "qtservices.h"

#include "tkeyvaluestore.h"

#include <QSettings>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

namespace {

class QSettingsStore final : public TKeyValueStore {
  // mutable: QSettings reads groups (childGroups) only between beginGroup
  // and endGroup
  mutable QSettings m_settings;

  static QString qKey(const std::string &key) {
    return QString::fromStdString(key);
  }

public:
  explicit QSettingsStore(const TFilePath &path)
      : m_settings(QString::fromStdWString(path.getWideString()),
                   QSettings::IniFormat) {}

  void useUtf8() override {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    m_settings.setIniCodec("UTF-8");
#endif
  }

  bool contains(const std::string &key) const override {
    return m_settings.contains(qKey(key));
  }

  std::wstring stringValue(const std::string &key,
                           const std::wstring &defaultValue) const override {
    return m_settings.value(qKey(key), QString::fromStdWString(defaultValue))
        .toString()
        .toStdWString();
  }

  void setStringValue(const std::string &key,
                      const std::wstring &value) override {
    m_settings.setValue(qKey(key), QString::fromStdWString(value));
  }

  bool canConvert(const std::string &key, ValueType type) const override {
    if (!m_settings.contains(qKey(key))) return false;
    const QVariant value = m_settings.value(qKey(key));
    switch (type) {
    case ValueType::Bool: return value.canConvert(QMetaType::Bool);
    case ValueType::Int: return value.canConvert(QMetaType::Int);
    case ValueType::Double: return value.canConvert(QMetaType::Double);
    case ValueType::String: return value.canConvert(QMetaType::QString);
    case ValueType::Size: return value.canConvert(QMetaType::QSize);
    case ValueType::StringMap: return value.canConvert(QMetaType::QVariantMap);
    }
    return false;
  }

  bool boolValue(const std::string &key, bool defaultValue) const override {
    return m_settings.value(qKey(key), defaultValue).toBool();
  }

  int intValue(const std::string &key, int defaultValue) const override {
    return m_settings.value(qKey(key), defaultValue).toInt();
  }

  double doubleValue(const std::string &key,
                     double defaultValue) const override {
    return m_settings.value(qKey(key), defaultValue).toDouble();
  }

  TDimension sizeValue(const std::string &key,
                       const TDimension &defaultValue) const override {
    const QSize size =
        m_settings.value(qKey(key), QSize(defaultValue.lx, defaultValue.ly))
            .toSize();
    return TDimension(size.width(), size.height());
  }

  StringMap stringMapValue(const std::string &key) const override {
    StringMap result;
    // a copy that lives while it is iterated (known issue 87)
    const QVariantMap map = m_settings.value(qKey(key)).toMap();
    for (auto it = map.begin(); it != map.end(); ++it) {
      const QString value = it.value().toString();
      result[it.key().toStdWString()] =
          value.isNull() ? std::optional<std::wstring>()
                         : std::optional<std::wstring>(value.toStdWString());
    }
    return result;
  }

  void setIntValue(const std::string &key, int value) override {
    m_settings.setValue(qKey(key), value);
  }

  void setDoubleValue(const std::string &key, double value) override {
    m_settings.setValue(qKey(key), value);
  }

  void setSizeValue(const std::string &key, const TDimension &value) override {
    m_settings.setValue(qKey(key), QSize(value.lx, value.ly));
  }

  void setStringMapValue(const std::string &key,
                         const StringMap &value) override {
    QVariantMap map;
    for (const auto &entry : value)
      map.insert(QString::fromStdWString(entry.first),
                 entry.second ? QString::fromStdWString(*entry.second)
                              : QString());
    m_settings.setValue(qKey(key), map);
  }

  void remove(const std::string &key) override {
    m_settings.remove(qKey(key));
  }

  std::vector<std::string> allKeys() const override {
    std::vector<std::string> keys;
    for (const QString &k : m_settings.allKeys()) keys.push_back(k.toStdString());
    return keys;
  }

  bool containsGroup(const std::string &group) const override {
    const QString path    = qKey(group);
    const int slash       = path.lastIndexOf('/');
    const QString name    = path.mid(slash + 1);
    const bool nested     = slash >= 0;
    if (nested) m_settings.beginGroup(path.left(slash));
    const bool found = m_settings.childGroups().contains(name);
    if (nested) m_settings.endGroup();
    return found;
  }

  void sync() override { m_settings.sync(); }
};

}  // namespace

std::unique_ptr<TKeyValueStore> openQSettingsStore(const TFilePath &path) {
  return std::unique_ptr<TKeyValueStore>(new QSettingsStore(path));
}
