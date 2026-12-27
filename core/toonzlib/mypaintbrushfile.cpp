#include "toonz/mypaintbrushfile.h"

#include "tconvert.h"

#include <cstring>

namespace {

//! A JSON value: as much of it as a brush needs.
struct Json {
  enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
  double number                                                = 0;
  std::string string;
  std::vector<Json> items;        // of an array or an object
  std::vector<std::string> keys;  // of an object, one for each item

  //! (null is nothing at all, as in json-c)
  const Json *find(const char *key) const {
    for (std::size_t i = 0; i < keys.size(); ++i)
      if (keys[i] == key) return items[i].kind == Null ? nullptr : &items[i];
    return nullptr;
  }
  //! As json_object_get_double().
  double toDouble() const {
    return kind == String ? toDoubleAsQString(string) : number;
  }
};

//! Reads JSON as json-c does by default, that is with a comma after the last
//! item let through (a brush in the library has one), but nothing else that
//! JSON does not have.
class Reader {
  const char *m_at, *m_end;

  static const int MaxDepth = 32;  // json-c's

  void space() {
    while (m_at < m_end && std::memchr(" \t\r\n", *m_at, 4)) ++m_at;
  }
  bool take(char c) {
    space();
    if (m_at == m_end || *m_at != c) return false;
    ++m_at;
    return true;
  }
  bool word(const char *word) {
    const std::size_t n = std::strlen(word);
    if (std::size_t(m_end - m_at) < n || std::memcmp(m_at, word, n))
      return false;
    m_at += n;
    return true;
  }

  bool hex4(unsigned &code) {
    if (m_end - m_at < 4) return false;
    code = 0;
    for (int i = 0; i < 4; ++i, ++m_at) {
      const char c = *m_at;
      code <<= 4;
      if (c >= '0' && c <= '9')
        code += c - '0';
      else if (c >= 'a' && c <= 'f')
        code += c - 'a' + 10;
      else if (c >= 'A' && c <= 'F')
        code += c - 'A' + 10;
      else
        return false;
    }
    return true;
  }

  static void addUtf8(std::string &s, unsigned code) {
    if (code < 0x80)
      s += char(code);
    else if (code < 0x800)
      s += char(0xC0 | code >> 6), s += char(0x80 | (code & 0x3F));
    else if (code < 0x10000)
      s += char(0xE0 | code >> 12), s += char(0x80 | (code >> 6 & 0x3F)),
          s += char(0x80 | (code & 0x3F));
    else
      s += char(0xF0 | code >> 18), s += char(0x80 | (code >> 12 & 0x3F)),
          s += char(0x80 | (code >> 6 & 0x3F)), s += char(0x80 | (code & 0x3F));
  }

  bool string(std::string &s) {
    if (!take('"')) return false;
    while (m_at < m_end && *m_at != '"') {
      if (*m_at != '\\') {
        s += *m_at++;
        continue;
      }
      if (++m_at == m_end) return false;
      static const char names[]  = "\"\\/bfnrt";
      static const char values[] = "\"\\/\b\f\n\r\t";
      const char c               = *m_at++;
      if (c == 'u') {
        unsigned code, low;
        if (!hex4(code)) return false;
        if (code >= 0xD800 && code < 0xDC00) {
          if (!word("\\u") || !hex4(low) || low < 0xDC00 || low >= 0xE000)
            return false;
          code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
        }
        addUtf8(s, code);
      } else if (const char *name = c ? std::strchr(names, c) : nullptr)
        s += values[name - names];
      else
        return false;
    }
    return take('"');
  }

  bool number(double &v) {
    const char *from  = m_at;
    const auto digits = [&] {
      const char *first = m_at;
      while (m_at < m_end && *m_at >= '0' && *m_at <= '9') ++m_at;
      return m_at > first;
    };
    if (*m_at == '-') ++m_at;
    if (!digits()) return false;
    if (m_at < m_end && *m_at == '.' && (++m_at, !digits())) return false;
    if (m_at < m_end && (*m_at == 'e' || *m_at == 'E')) {
      ++m_at;
      if (m_at < m_end && (*m_at == '+' || *m_at == '-')) ++m_at;
      if (!digits()) return false;
    }
    bool ok = false;
    v       = toDoubleAsQString(std::string(from, m_at), &ok);
    return ok;
  }

  bool items(Json &json, int depth) {
    const bool isObject = json.kind == Json::Object;
    const char end      = isObject ? '}' : ']';
    while (!take(end)) {
      std::string key;
      if (isObject && (!string(key) || !take(':'))) return false;
      Json item;
      if (!value(item, depth + 1)) return false;
      std::size_t i = json.items.size();
      if (isObject)  // the last of a name is the one there is
        for (i = 0; i < json.keys.size() && json.keys[i] != key;) ++i;
      if (i < json.items.size())
        json.items[i] = std::move(item);
      else {
        json.items.push_back(std::move(item));
        if (isObject) json.keys.push_back(std::move(key));
      }
      if (!take(',')) return take(end);
    }
    return true;
  }

  bool value(Json &json, int depth) {
    space();
    if (m_at == m_end || depth >= MaxDepth) return false;
    switch (*m_at) {
    case '{':
      json.kind = Json::Object;
      return ++m_at, items(json, depth);
    case '[':
      json.kind = Json::Array;
      return ++m_at, items(json, depth);
    case '"':
      json.kind = Json::String;
      return string(json.string);
    case 't':
      json.kind = Json::Bool, json.number = 1;
      return word("true");
    case 'f':
      json.kind = Json::Bool;
      return word("false");
    case 'n':
      return word("null");
    default:
      json.kind = Json::Number;
      return number(json.number);
    }
  }

public:
  explicit Reader(const std::string &text)
      : m_at(text.data()), m_end(text.data() + text.size()) {}

  // (what follows the value is not looked at, as json-c does)
  bool read(Json &json) { return value(json, 0); }
};

}  // namespace

//-----------------------------------------------------------------------------

bool MyPaintBrushFile::read(const std::string &text) {
  settings.clear();

  Json file;
  if (!Reader(text).read(file)) return false;
  const Json *version = file.find("version"), *all = file.find("settings");
  if (!version || version->toDouble() != 3 || !all) return false;

  bool any = false;
  for (std::size_t i = 0; i < all->keys.size(); ++i) {
    const Json &from  = all->items[i];
    const Json *value = from.find("base_value"), *inputs = from.find("inputs");
    if (!value) continue;
    Setting setting;
    setting.key       = all->keys[i];
    setting.baseValue = float(value->toDouble());
    for (std::size_t j = 0; inputs && j < inputs->keys.size(); ++j) {
      Input input;
      input.key = inputs->keys[j];
      for (const Json &point : inputs->items[j].items)
        if (point.items.size() >= 2)
          input.points.push_back({float(point.items[0].toDouble()),
                                  float(point.items[1].toDouble())});
      setting.inputs.push_back(std::move(input));
    }
    settings.push_back(std::move(setting));
    any = any || inputs;
  }
  return any;
}
