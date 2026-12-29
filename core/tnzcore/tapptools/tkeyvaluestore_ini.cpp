// The settings files of the desktop, read and written without Qt: what
// QSettings (5.15, IniFormat, as on Linux and macOS) reads from a file is read
// here, and what it writes is written here, byte for byte, so that the
// applications with and without Qt can share them
// (test_tkeyvaluestore_qt.cpp runs both). What is different on purpose:
//  - a value set is what a file would give back at once (QSettings keeps an
//    int an int until the next start);
//  - values only Qt has (a colour, a date) are kept as they are in the file
//    and read as nothing;
//  - in a UTF-8 file characters beyond U+FFFF stay (QSettings loses them);
//  - there is no lock file: whoever writes reads the file again just before.

#include "tkeyvaluestore.h"

#include "tconvert.h"
#include "tfilepath_io.h"
#include "tsystem.h"
#include "../tsystem/tsystem_qtsemantics.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <set>

namespace {

typedef std::u16string Text;
typedef TKeyValueStore::StringMap StringMap;

Text wide(const std::string &latin1) {
  Text s;
  for (unsigned char c : latin1) s.push_back(c);
  return s;
}

std::string toLatin1(const Text &s) {
  std::string bytes;
  for (char16_t c : s) bytes.push_back(c < 0x100 ? char(c) : '?');
  return bytes;
}

bool startsWith(const Text &s, const char *with) {
  return s.compare(0, std::strlen(with), wide(with)) == 0;
}

Text fromKey(const std::string &key) {
  return toUtf16AsQString(::to_wstring(key));
}

bool isBlank(char c) { return c == ' ' || c == '\t'; }
bool isSpace(char c) { return isBlank(c) || c == '\n' || c == '\r'; }
bool isLineEnd(char c) { return c == '\n' || c == '\r'; }

int hexDigit(char16_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string hex(unsigned v, const char *format) {
  char buffer[16];
  std::snprintf(buffer, sizeof buffer, format, v);
  return buffer;
}

//-----------------------------------------------------------------------------
// Numbers, as QString has them

// QString::toLongLong
long long toLongLong(const Text &text, bool *ok = nullptr) {
  if (ok) *ok = false;
  size_t i = 0, end = text.size();
  auto space = [](char16_t c) {
    return c == ' ' || (c >= 9 && c <= 13) || c == 0x85 || c == 0xa0;
  };
  while (i < end && space(text[i])) ++i;
  while (end > i && space(text[end - 1])) --end;
  const bool isNegative = i < end && text[i] == '-';
  if (i < end && (text[i] == '-' || text[i] == '+')) ++i;
  if (i == end) return 0;
  const unsigned long long most =
      isNegative ? 1ull + LLONG_MAX : (unsigned long long)LLONG_MAX;
  unsigned long long v = 0;
  for (; i < end; ++i) {
    if (text[i] < '0' || text[i] > '9') return 0;
    const unsigned digit = text[i] - '0';
    if (v > (most - digit) / 10) return 0;
    v = 10 * v + digit;
  }
  if (ok) *ok = true;
  return isNegative ? (long long)(0 - v) : (long long)v;
}

int toInt(const Text &text) {  // QString::toInt
  const long long v = toLongLong(text);
  return v < INT_MIN || v > INT_MAX ? 0 : int(v);
}

// QString::number(v, 'g', QLocale::FloatingPointShortest), which is
// QVariant(double).toString()
std::string shortest(double v) {
  if (v != v) return "nan";
  if (v == HUGE_VAL) return "inf";
  if (v == -HUGE_VAL) return "-inf";
  if (v == 0) return "0";
  char buffer[40];
  for (int digits = 0; digits < 17; ++digits) {
    std::snprintf(buffer, sizeof buffer, "%.*e", digits, v);
    if (std::strtod(buffer, nullptr) == v) break;
  }
  std::string digits;
  const char *c         = buffer;
  const bool isNegative = *c == '-';
  if (isNegative) ++c;
  for (; *c != 'e'; ++c)
    if (*c != '.') digits.push_back(*c);
  const int point = std::atoi(c + 1) + 1;  // digits before the decimal point
  const int count = int(digits.size());

  int longest = 6;  // the longer of the two ways is not taken
  if (point > 0) {
    longest = count + 4;
    longest += point <= 10 ? 1 : point > 100 ? 2 : 1;
    if (count > point) ++longest;
  }
  std::string s;
  if (point != count && (point <= -4 || point > longest)) {
    s = digits.substr(0, 1);
    if (count > 1) s += "." + digits.substr(1);
    s += point - 1 < 0 ? "e-" : "e+";
    s += hex(unsigned(std::abs(point - 1)), "%02u");
  } else if (point <= 0)
    s = "0." + std::string(-point, '0') + digits;
  else if (point >= count)
    s = digits + std::string(point - count, '0');
  else
    s = digits.substr(0, point) + "." + digits.substr(point);
  return isNegative ? "-" + s : s;
}

//-----------------------------------------------------------------------------
// The binary form QSettings gives a map (QDataStream, version Qt_4_0)

class Reader {
  const std::string &m_bytes;
  size_t m_at = 0;

public:
  bool ok = true;
  explicit Reader(const std::string &bytes) : m_bytes(bytes) {}

  std::uint64_t number(int size) {
    if (m_bytes.size() - m_at < size_t(size)) ok = false;
    std::uint64_t v = 0;
    for (; ok && size; --size) v = v << 8 | (unsigned char)m_bytes[m_at++];
    return v;
  }
  std::optional<std::string> bytes() {
    const std::uint32_t size = std::uint32_t(number(4));
    if (!ok || size == 0xffffffffu) return std::nullopt;
    if (m_bytes.size() - m_at < size) {
      ok = false;
      return std::nullopt;
    }
    m_at += size;
    return m_bytes.substr(m_at - size, size);
  }
  std::optional<std::wstring> text() {
    const std::optional<std::string> s = bytes();
    if (!s) return std::nullopt;
    Text units;
    for (size_t i = 0; i + 1 < s->size(); i += 2)
      units.push_back(
          char16_t((unsigned char)(*s)[i] << 8 | (unsigned char)(*s)[i + 1]));
    return fromUtf16AsQString(units);
  }
  StringMap map() {
    StringMap values;
    for (std::uint32_t n = std::uint32_t(number(4)); ok && n; --n) {
      const std::wstring key = text().value_or(L"");
      values[key]            = variant();
    }
    return values;
  }
  // QVariant::toString() of it
  std::optional<std::wstring> variant() {
    auto of = [](const std::string &s) { return ::to_wstring(s); };
    switch (number(4)) {
    case 0:  // none; followed by a text
      text();
      return std::nullopt;
    case 1:
      return number(1) ? L"true" : L"false";
    case 2:
      return std::to_wstring(std::int32_t(number(4)));
    case 3:
      return std::to_wstring(std::uint32_t(number(4)));
    case 4:
      return std::to_wstring(std::int64_t(number(8)));
    case 5:
      return std::to_wstring(number(8));
    case 6: {
      const std::uint64_t bits = number(8);
      double v;
      std::memcpy(&v, &bits, sizeof v);
      return of(shortest(v));
    }
    case 8:
      map();
      return std::nullopt;
    case 9:
      for (std::uint32_t n = std::uint32_t(number(4)); ok && n; --n) variant();
      return std::nullopt;
    case 10:
      return text();
    case 11: {
      const std::uint32_t size = std::uint32_t(number(4));
      std::optional<std::wstring> only;
      for (std::uint32_t n = size; ok && n; --n) only = text();
      return size == 1 ? only : std::nullopt;
    }
    case 12: {
      const std::optional<std::string> s = bytes();
      return s ? of(*s) : std::optional<std::wstring>();
    }
    default:
      ok = false;
      return std::nullopt;
    }
  }
};

void write(std::string &bytes, std::uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8)
    bytes.push_back(char(v >> shift));
}

void write(std::string &bytes, const Text &s) {
  write(bytes, std::uint32_t(2 * s.size()));
  for (char16_t c : s) bytes.push_back(char(c >> 8)), bytes.push_back(char(c));
}

const std::uint32_t kMap = 8, kString = 10;

Text mapText(const StringMap &values) {
  std::map<Text, std::optional<Text>> sorted;  // as QString sorts
  for (const auto &[key, value] : values)
    sorted[toUtf16AsQString(key)] =
        value ? std::optional<Text>(toUtf16AsQString(*value)) : std::nullopt;
  std::string bytes;
  write(bytes, kMap);
  write(bytes, std::uint32_t(sorted.size()));
  for (auto it = sorted.rbegin(); it != sorted.rend();
       ++it) {  // the last first
    write(bytes, it->first);
    write(bytes, kString);
    if (it->second)
      write(bytes, *it->second);
    else
      write(bytes, 0xffffffffu);
  }
  return wide("@Variant(" + bytes + ")");
}

//-----------------------------------------------------------------------------
// A value's text in the file, before it is escaped: what is no string starts
// with an @, and a string that starts with one has two

struct Meaning {
  enum Kind { None, String, Bytes, Numbers, Size, Variant } kind;
  Text text;                 // String; Bytes: as they are; Variant: the bytes
  std::vector<int> numbers;  // Numbers, Size
};

Text stringText(const Text &s) {
  if (s.find(u'\0') != Text::npos) return wide("@String(") + s + u")";
  return !s.empty() && s[0] == '@' ? u"@" + s : s;
}

Meaning meaning(const Text &s) {
  auto inside = [&s](const char *type) {
    const size_t from = std::strlen(type);
    return s.substr(from, s.size() - from - 1);
  };
  if (s.empty() || s[0] != '@') return {Meaning::String, s, {}};
  if (s.back() == ')') {
    if (startsWith(s, "@ByteArray("))
      return {Meaning::Bytes, wide(toLatin1(inside("@ByteArray("))), {}};
    if (startsWith(s, "@String("))
      return {Meaning::String, inside("@String("), {}};
    if (startsWith(s, "@Variant(") || startsWith(s, "@DateTime("))
      return {Meaning::Variant, inside("@Variant("), {}};
    if (s == wide("@Invalid()")) return {Meaning::None, {}, {}};
    for (const auto &[type, count] :
         {std::pair<const char *, size_t>("@Rect(", 4),
          {"@Size(", 2},
          {"@Point(", 2}}) {
      if (!startsWith(s, type)) continue;
      std::vector<int> numbers;
      Text item;
      for (char16_t c : s.substr(std::strlen(type))) {
        if (c == ' ' || c == ')') numbers.push_back(toInt(item));
        if (c == ' ')
          item.clear();
        else if (c != ')')
          item.push_back(c);
      }
      if (numbers.size() == count)
        return {count == 2 && s[1] == 'S' ? Meaning::Size : Meaning::Numbers,
                wide(type), numbers};
    }
  }
  if (s.size() > 1 && s[1] == '@') return {Meaning::String, s.substr(1), {}};
  return {Meaning::String, s, {}};
}

// what QSettings writes when it has read this
Text rewritten(const Text &s) {
  const Meaning m = meaning(s);
  switch (m.kind) {
  case Meaning::String:
    return stringText(m.text);
  case Meaning::Bytes:
    return wide("@ByteArray(") + m.text + u")";
  case Meaning::Numbers:
  case Meaning::Size: {
    std::string numbers;
    for (int v : m.numbers)
      numbers += (numbers.empty() ? "" : " ") + std::to_string(v);
    return m.text + wide(numbers) + u")";
  }
  default:
    return s;
  }
}

struct Value {
  std::vector<Text> items;
  bool isList = false;

  Value() = default;
  explicit Value(const Text &text) : items{text} {}

  // the value of which QVariant makes something else, if it is one string
  std::optional<Text> text() const {
    if (isList) return std::nullopt;
    const Meaning m = meaning(items[0]);
    if (m.kind == Meaning::String) return m.text;
    if (m.kind == Meaning::Bytes)
      // as far as the first 0
      return toUtf16AsQString(::to_wstring(toLatin1(m.text).c_str()));
    return std::nullopt;
  }
  std::optional<StringMap> map() const {
    if (isList || !startsWith(items[0], "@Variant(")) return std::nullopt;
    const Meaning m = meaning(items[0]);
    if (m.kind != Meaning::Variant) return std::nullopt;
    const std::string bytes = toLatin1(m.text);
    Reader reader(bytes);
    if (reader.number(4) != kMap || !reader.ok) return std::nullopt;
    StringMap values = reader.map();
    return reader.ok ? values : StringMap();
  }
};

typedef std::map<Text, Value> Values;  // sorted as QString sorts

//-----------------------------------------------------------------------------
// Reading

struct Line {
  size_t start, end, equals;  // equals: npos where there is no =
};

// The next line from `at` on, which moves behind it. A line can go on behind
// a \ and inside quotes, and ends before a ; outside of them.
bool nextLine(const std::string &data, size_t &at, Line &line) {
  const size_t size = data.size();
  bool isQuoted     = false;
  size_t start = at, equals = std::string::npos;
  while (start < size && isSpace(data[start])) ++start;
  size_t i = start;
  while (i < size) {
    const char c = data[i++];
    if (c == '=') {
      if (!isQuoted && equals == std::string::npos) equals = i - 1;
    } else if (isLineEnd(c)) {
      if (i == start + 1)
        ++start;
      else if (!isQuoted) {
        --i;
        break;
      }
    } else if (c == '\\') {
      if (i < size) {
        const char first = data[i++];
        if (i < size && isLineEnd(first) && isLineEnd(data[i]) &&
            data[i] != first)
          ++i;
      }
    } else if (c == '"')
      isQuoted = !isQuoted;
    else if (c == ';') {
      if (i == start + 1) {  // a comment
        while (i < size && !isLineEnd(data[i])) ++i;
        while (i < size && isSpace(data[i])) ++i;
        start = i;
      } else if (!isQuoted) {
        --i;
        break;
      }
    }
  }
  at   = i;
  line = {start, i, equals};
  return i > start;
}

Text readKey(const std::string &s) {
  Text key;
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '\\') {
      key.push_back('/');
      ++i;
      continue;
    }
    if (s[i] == '%' && i + 1 < s.size()) {
      const bool isLong  = s[i + 1] == 'U';
      const size_t first = i + 1 + isLong, count = isLong ? 4 : 2;
      // the digits as QByteArray::toUShort reads them, in base 16
      if (first + count <= s.size()) {
        const std::string digits = s.substr(first, count);
        char *end                = nullptr;
        const unsigned long v    = std::strtoul(digits.c_str(), &end, 16);
        if (end && !*end && digits.find('-') == std::string::npos) {
          key.push_back(char16_t(v));
          i = first + count;
          continue;
        }
      }
    }
    key.push_back((unsigned char)s[i++]);
  }
  return key;
}

Value readValue(const std::string &s, bool isUtf8) {
  static const char kEscapes[][2] = {{'a', '\a'},  {'b', '\b'}, {'f', '\f'},
                                     {'n', '\n'},  {'r', '\r'}, {'t', '\t'},
                                     {'v', '\v'},  {'"', '"'},  {'?', '?'},
                                     {'\'', '\''}, {'\\', '\\'}};
  Value value;
  Text item;
  bool isQuoted = false, wasQuoted = false;
  size_t i  = 0;
  auto skip = [&] {
    while (i < s.size() && isBlank(s[i])) ++i;
  };
  size_t kept = 0;  // what came with a \ or before it is no space at the end
  auto chop   = [&] {
    while (item.size() > kept && (item.back() == ' ' || item.back() == '\t'))
      item.pop_back();
  };
  auto finish = [&] {
    value.items.push_back(item);
    item.clear();
    kept = 0;
  };
  skip();
  while (i < s.size()) {
    if (s[i] == '\\') {
      const char c = ++i < s.size() ? s[i++] : 0;
      const auto escape =
          std::find_if(std::begin(kEscapes), std::end(kEscapes),
                       [c](const char *e) { return e[0] == c; });
      if (escape != std::end(kEscapes))
        item.push_back((*escape)[1]);
      else if (c == 'x' && i < s.size() && hexDigit((unsigned char)s[i]) >= 0) {
        std::uint32_t v = 0;
        for (; i < s.size() && hexDigit((unsigned char)s[i]) >= 0; ++i)
          v = v << 4 | std::uint32_t(hexDigit((unsigned char)s[i]));
        item.push_back(char16_t(v));
      } else if (c >= '0' && c <= '7') {
        std::uint32_t v = std::uint32_t(c - '0');
        for (; i < s.size() && s[i] >= '0' && s[i] <= '7'; ++i)
          v = v << 3 | std::uint32_t(s[i] - '0');
        item.push_back(char16_t(v));
      } else if (isLineEnd(c) && i < s.size() && isLineEnd(s[i]) && s[i] != c)
        ++i;
      // any other is left out
      kept = item.size();
    } else if (s[i] == '"') {
      ++i;
      wasQuoted = true;
      isQuoted  = !isQuoted;
      if (!isQuoted) skip();
    } else if (s[i] == ',' && !isQuoted) {
      if (!wasQuoted) chop();
      value.isList = true;
      finish();
      wasQuoted = false;
      ++i;
      skip();
    } else {
      size_t end = i + 1;
      while (end < s.size() && !std::strchr("\\\",", s[end] ? s[end] : ' '))
        ++end;
      const std::string plain = s.substr(i, end - i);
      item += isUtf8 ? toUtf16AsQString(::to_wstring(plain)) : wide(plain);
      i = end;
    }
  }
  if (!wasQuoted) chop();
  finish();
  return value;
}

std::string lowercase(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

std::string trimmed(const std::string &s) {
  size_t from = 0, to = s.size();
  auto space = [](char c) { return c == ' ' || (c >= 9 && c <= 13); };
  while (from < to && space(s[from])) ++from;
  while (to > from && space(s[to - 1])) --to;
  return s.substr(from, to - from);
}

Values read(const std::string &data, bool &isUtf8) {
  // the file is UTF-8 then, and stays it; the mark is part of the first key
  // when there is no section
  const bool hasMark = data.compare(0, 3, "\xef\xbb\xbf") == 0;
  if (hasMark) isUtf8 = true;
  // the lines of each section, in the order of the sections' names
  std::map<Text, std::string> sections;
  Text section;
  size_t at = hasMark ? 3 : 0, from = 0;
  Line line;
  while (nextLine(data, at, line)) {
    if (data[line.start] != '[') continue;
    sections[section] += data.substr(from, line.start - from);
    size_t close = data.find(']', line.start);
    if (close == std::string::npos || close >= line.end) close = line.end;
    const std::string name =
        trimmed(data.substr(line.start + 1, close - line.start - 1));
    if (lowercase(name) == "general")
      section.clear();
    else
      section = (lowercase(name) == "%general" ? wide(name.substr(1))
                                               : readKey(name)) +
                u"/";
    from = at;
  }
  sections[section] += data.substr(std::min(from, data.size()));

  Values values;
  for (const auto &[name, lines] : sections)
    for (at = 0; nextLine(lines, at, line);) {
      if (line.equals == std::string::npos) continue;
      size_t end = line.equals;
      while (end > line.start && isBlank(lines[end - 1])) --end;
      values[name + readKey(lines.substr(line.start, end - line.start))] =
          readValue(lines.substr(line.equals + 1, line.end - line.equals - 1),
                    isUtf8);
    }
  return values;
}

//-----------------------------------------------------------------------------
// Writing

std::string writtenKey(const Text &key) {
  std::string s;
  for (char16_t c : key)
    if (c == '/')
      s += '\\';
    else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')
      s += char(c);
    else
      s += hex(c, c < 0x100 ? "%%%02X" : "%%U%04X");
  return s;
}

std::string writtenItem(const Text &text, bool isUtf8) {
  std::string s;
  for (const char *type : {"@ByteArray(", "@Variant(", "@DateTime("})
    if (startsWith(text, type)) isUtf8 = false;  // bytes, not text
  bool needsQuotes = false, wasNumber = false;
  for (size_t i = 0; i < text.size(); ++i) {
    const char16_t c = text[i];
    if (c == ';' || c == ',' || c == '=') needsQuotes = true;
    if (wasNumber && hexDigit(c) >= 0) {  // or it would belong to the number
      s += hex(c, "\\x%x");
      continue;
    }
    wasNumber = false;
    if (c == 0) {
      s += "\\0";
      wasNumber = true;
    } else if (c >= '\a' && c <= '\r')
      s += {'\\', "abtnvfr"[c - '\a']};
    else if (c == '"' || c == '\\')
      s += {'\\', char(c)};
    else if (c <= 0x1f || (c >= 0x7f && !isUtf8)) {
      s += hex(c, "\\x%x");
      wasNumber = true;
    } else if (c >= 0x7f) {
      const bool isPair = c >= 0xd800 && c < 0xdc00 && i + 1 < text.size() &&
                          text[i + 1] >= 0xdc00 && text[i + 1] < 0xe000;
      s += toUtf8AsQString(fromUtf16AsQString(text.substr(i, 1 + isPair)));
      i += isPair;
    } else
      s += char(c);
  }
  if (needsQuotes || (!s.empty() && (s.front() == ' ' || s.back() == ' ')))
    s = '"' + s + '"';
  return s;
}

std::string written(const Values &values, bool isUtf8) {
  // (a key can begin with a /, and is among those without a section then)
  std::map<Text, std::map<Text, std::string>> sections;
  for (const auto &[key, value] : values) {
    const size_t slash = key.find('/');
    const Text name    = slash == Text::npos ? Text() : key.substr(0, slash);
    std::string line;
    for (const Text &item : value.items)
      line += (&item == &value.items[0] ? "" : ", ") +
              writtenItem(rewritten(item), isUtf8);
    sections[name][slash == Text::npos ? key : key.substr(slash + 1)] = line;
  }
  std::string s;
  for (const auto &[section, lines] : sections) {
    std::string name = writtenKey(section);
    if (name.empty())
      name = "General";
    else if (lowercase(name) == "general")
      name = "%General";
    s += (s.empty() ? "[" : "\n[") + name + "]\n";
    for (const auto &[key, line] : lines)
      s += writtenKey(key) + '=' + line + '\n';
  }
  return s;
}

//-----------------------------------------------------------------------------

class IniStore final : public TKeyValueStore {
  const TFilePath m_path;
  mutable bool m_isUtf8 = false;
  // the file as it was read, with what was set since; read when first asked
  mutable std::optional<Values> m_values;
  Values m_set;
  std::set<Text> m_removed;

  // nothing when there is a file but it cannot be read
  std::optional<Values> readFile() const {
    Tifstream is(m_path);
    if (!is.isOpen()) {
      if (TFileStatus(m_path).doesExist()) return std::nullopt;
      return Values();
    }
    const std::string data{std::istreambuf_iterator<char>(is), {}};
    if (is.bad()) return std::nullopt;
    return read(data, m_isUtf8);
  }
  Values &values() const {
    if (!m_values) m_values = readFile().value_or(Values());
    return *m_values;
  }
  const Value *find(const std::string &key) const {
    const auto it = values().find(fromKey(key));
    return it == values().end() ? nullptr : &it->second;
  }
  void set(const std::string &key, const Text &text) {
    const Text k = fromKey(key);
    values()[k] = m_set[k] = Value(text);
    m_removed.erase(k);
  }

public:
  explicit IniStore(const TFilePath &path) : m_path(path) {}
  ~IniStore() override {
    try {
      sync();
    } catch (...) {
    }
  }

  void useUtf8() override {
    m_isUtf8 = true;
    if (m_set.empty() && m_removed.empty()) m_values.reset();
  }

  bool contains(const std::string &key) const override { return find(key); }

  std::wstring stringValue(const std::string &key,
                           const std::wstring &defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    return fromUtf16AsQString(v->text().value_or(Text()));
  }
  void setStringValue(const std::string &key,
                      const std::wstring &value) override {
    set(key, stringText(toUtf16AsQString(value)));
  }

  bool canConvert(const std::string &key, ValueType type) const override {
    const Value *v = find(key);
    if (!v) return false;
    if (v->isList) return false;
    switch (type) {
    case ValueType::Size:
      return meaning(v->items[0]).kind == Meaning::Size;
    case ValueType::StringMap:
      return v->map().has_value();
    default:
      return v->text().has_value();
    }
  }

  bool boolValue(const std::string &key, bool defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    const std::wstring s =
        toLowerAsQString(fromUtf16AsQString(v->text().value_or(Text())));
    return !(s.empty() || s == L"0" || s == L"false");
  }
  int intValue(const std::string &key, int defaultValue) const override {
    const Value *v = find(key);
    return v ? int(toLongLong(v->text().value_or(Text()))) : defaultValue;
  }
  double doubleValue(const std::string &key,
                     double defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    return toDoubleAsQString(
        toUtf8AsQString(fromUtf16AsQString(v->text().value_or(Text()))));
  }
  TDimension sizeValue(const std::string &key,
                       const TDimension &defaultValue) const override {
    const Value *v = find(key);
    if (!v) return defaultValue;
    if (!v->isList) {
      const Meaning m = meaning(v->items[0]);
      if (m.kind == Meaning::Size)
        return TDimension(m.numbers[0], m.numbers[1]);
    }
    return TDimension(-1, -1);  // as QSize()
  }
  StringMap stringMapValue(const std::string &key) const override {
    const Value *v = find(key);
    return v ? v->map().value_or(StringMap()) : StringMap();
  }

  void setIntValue(const std::string &key, int value) override {
    set(key, wide(std::to_string(value)));
  }
  void setDoubleValue(const std::string &key, double value) override {
    set(key, wide(shortest(value)));
  }
  void setSizeValue(const std::string &key, const TDimension &value) override {
    set(key, wide("@Size(" + std::to_string(value.lx) + " " +
                  std::to_string(value.ly) + ")"));
  }
  void setStringMapValue(const std::string &key,
                         const StringMap &value) override {
    set(key, mapText(value));
  }

  void remove(const std::string &key) override {
    const Text k = fromKey(key), under = k + u"/";
    Values &all = values();
    for (auto it = all.begin(); it != all.end();) {
      if (it->first != k && it->first.compare(0, under.size(), under) != 0) {
        ++it;
        continue;
      }
      m_set.erase(it->first);
      m_removed.insert(it->first);
      it = all.erase(it);
    }
  }

  bool containsGroup(const std::string &group) const override {
    const Text under = fromKey(group) + u"/";
    const auto it    = values().lower_bound(under);
    return it != values().end() &&
           it->first.compare(0, under.size(), under) == 0;
  }
  std::vector<std::string> allKeys() const override {
    std::vector<std::string> keys;
    for (const auto &entry : values())
      keys.push_back(toUtf8AsQString(fromUtf16AsQString(entry.first)));
    return keys;
  }

  // What was set and removed goes into the file as it is now, which another
  // program may have changed; the file is replaced as a whole.
  void sync() override {
    if (m_set.empty() && m_removed.empty()) return;
    std::optional<Values> now = readFile();
    if (!now) return;
    for (const Text &key : m_removed) now->erase(key);
    for (const auto &entry : m_set) (*now)[entry.first] = entry.second;

    // where a link leads to, the link stays
    const std::wstring target =
        TSystemQtSemantics::canonicalFilePath(m_path.getWideString());
    const TFilePath path = target.empty() ? m_path : TFilePath(target);
    const TFilePath beside(path.getWideString() + L".new");
    TSystemQtSemantics::mkpath(path.getParentDir().getWideString());
    {
      Tofstream os(beside);
      if (!os.isOpen()) return;
      const std::string data = written(*now, m_isUtf8);
      os.write(data.data(), std::streamsize(data.size()));
      os.flush();
      if (!os) {
        os.close();
        TSystem::deleteFile(beside);
        return;
      }
    }
    TSystem::replaceFile(path, beside);
    m_values = std::move(now);
    m_set.clear();
    m_removed.clear();
  }
};

}  // namespace

std::unique_ptr<TKeyValueStore> TKeyValueStore::openIni(const TFilePath &path) {
  return std::unique_ptr<TKeyValueStore>(new IniStore(path));
}
