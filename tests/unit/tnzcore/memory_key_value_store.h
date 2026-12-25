// A TKeyValueStore in memory, for the tests (both builds and the iPad
// simulator; no Qt): it keeps each value as it was set, typed, in a map the
// test owns. Reading text as a number or a bool follows QVariant's rules
// closely enough for the tests (a whole number, "false"/"0"/"" are false),
// not to the byte; the tests that need QSettings' own rules use the
// desktop store (test_tkeyvaluestore_qt.cpp, test_preferences_ini.cpp).

#pragma once

#include "tkeyvaluestore.h"

#include <cwchar>
#include <cwctype>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace nexttoonz_test {

class MemoryKeyValueStore : public TKeyValueStore {
public:
  typedef std::variant<std::wstring, int, double, TDimension, StringMap> Value;
  typedef std::map<std::string, Value> Values;

  explicit MemoryKeyValueStore(Values &values) : m_values(values) {}

  bool contains(const std::string &key) const override {
    return m_values.count(key) != 0;
  }

  std::wstring stringValue(const std::string &key,
                           const std::wstring &defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (auto s = std::get_if<std::wstring>(v)) return *s;
    if (auto i = std::get_if<int>(v)) return std::to_wstring(*i);
    if (auto d = std::get_if<double>(v)) return std::to_wstring(*d);
    return L"";
  }

  void setStringValue(const std::string &key,
                      const std::wstring &value) override {
    m_values[key] = value;
  }

  bool canConvert(const std::string &key, ValueType type) const override {
    const Value *v = find(key);
    if (!v) return false;
    switch (type) {
    case ValueType::Size: return std::holds_alternative<TDimension>(*v);
    case ValueType::StringMap: return std::holds_alternative<StringMap>(*v);
    default:
      return !std::holds_alternative<TDimension>(*v) &&
             !std::holds_alternative<StringMap>(*v);
    }
  }

  bool boolValue(const std::string &key, bool defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (auto i = std::get_if<int>(v)) return *i != 0;
    if (auto d = std::get_if<double>(v)) return *d != 0;
    if (auto s = std::get_if<std::wstring>(v)) {
      std::wstring lower;
      for (wchar_t c : *s) lower += (wchar_t)std::towlower(c);
      return !(lower.empty() || lower == L"0" || lower == L"false");
    }
    return false;
  }

  int intValue(const std::string &key, int defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (auto i = std::get_if<int>(v)) return *i;
    if (auto d = std::get_if<double>(v)) return (int)*d;
    if (auto s = std::get_if<std::wstring>(v)) {
      wchar_t *end = nullptr;
      const long n = std::wcstol(s->c_str(), &end, 10);
      return !s->empty() && end && *end == 0 ? (int)n : 0;
    }
    return 0;
  }

  double doubleValue(const std::string &key,
                     double defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (auto i = std::get_if<int>(v)) return *i;
    if (auto d = std::get_if<double>(v)) return *d;
    if (auto s = std::get_if<std::wstring>(v)) {
      wchar_t *end = nullptr;
      const double n = std::wcstod(s->c_str(), &end);
      return !s->empty() && end && *end == 0 ? n : 0;
    }
    return 0;
  }

  TDimension sizeValue(const std::string &key,
                       const TDimension &defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (auto d = std::get_if<TDimension>(v)) return *d;
    return TDimension(-1, -1);  // QSize()
  }

  StringMap stringMapValue(const std::string &key) const override {
    const Value *v = find(key);
    if (v)
      if (auto m = std::get_if<StringMap>(v)) return *m;
    return StringMap();
  }

  void setIntValue(const std::string &key, int value) override {
    m_values[key] = value;
  }
  void setDoubleValue(const std::string &key, double value) override {
    m_values[key] = value;
  }
  void setSizeValue(const std::string &key, const TDimension &value) override {
    m_values[key] = value;
  }
  void setStringMapValue(const std::string &key,
                         const StringMap &value) override {
    m_values[key] = value;
  }

  void remove(const std::string &key) override {
    const std::string prefix = key + "/";
    for (auto it = m_values.begin(); it != m_values.end();)
      if (it->first == key || it->first.compare(0, prefix.size(), prefix) == 0)
        it = m_values.erase(it);
      else
        ++it;
  }

  std::vector<std::string> allKeys() const override {
    std::vector<std::string> keys;
    for (const auto &entry : m_values) keys.push_back(entry.first);
    return keys;
  }

  bool containsGroup(const std::string &group) const override {
    const std::string prefix = group + "/";
    for (const auto &entry : m_values)
      if (entry.first.compare(0, prefix.size(), prefix) == 0) return true;
    return false;
  }

  void sync() override {}

  // the value as text, for the tests' checks ("" if it is not text)
  static std::wstring text(const Values &values, const std::string &key) {
    auto it = values.find(key);
    if (it == values.end()) return L"";
    auto s = std::get_if<std::wstring>(&it->second);
    return s ? *s : L"";
  }

private:
  Values &m_values;

  const Value *find(const std::string &key) const {
    auto it = m_values.find(key);
    return it == m_values.end() ? nullptr : &it->second;
  }
};

}  // namespace nexttoonz_test
