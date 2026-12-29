// The desktop's TKeyValueStore against the QSettings code tenv had before
// step 6b of doc/nexttoonz_core_noqt.md, and tenv's SystemVar.ini going
// through whatever store is injected. Built in the Qt build only.
//
//  - Reading: the same ini files (written by QSettings and by hand: commas,
//    which QSettings reads as lists, quotes, backslashes, escapes, non-ASCII,
//    sections, @String) give the same value for every key, through the old
//    code (QSettings::value(key).toString() into a TFilePath) and the store.
//  - Writing: setting the same values in copies of the same files, the old
//    way and through the store, leaves the same bytes.
//  - tenv: with a memory store injected, TEnv reads the system variables
//    from it, and on Linux writes the stuff folder's root into it.

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tkeyvaluestore.h"

#include "memory_key_value_store.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSize>
#include <QStringList>
#include <QString>
#include <QTemporaryDir>
#include <QVariant>
#include <QVariantMap>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace {

QByteArray readAll(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return QByteArray("<missing>");
  return f.readAll();
}

void writeAll(const QString &path, const QByteArray &bytes) {
  QFile f(path);
  ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
  f.write(bytes);
}

// EnvGlobals::getSystemVarPath before step 6b
std::wstring oldRead(const QString &file, const std::string &varName) {
  QSettings settings(file, QSettings::IniFormat);
  QString qStr      = QString::fromStdString(varName);
  QString systemVar = settings.value(qStr).toString();
  return TFilePath(systemVar.toStdWString()).getWideString();
}

// the same through the store
std::wstring newRead(const QString &file, const std::string &varName) {
  std::unique_ptr<TKeyValueStore> settings =
      TKeyValueStore::open(TFilePath(file.toStdWString()));
  return TFilePath(settings->stringValue(varName)).getWideString();
}

// writeRootVar before step 6b
void oldWrite(const QString &file, const std::string &key,
              const TFilePath &value) {
  QSettings settings(file, QSettings::IniFormat);
  settings.setValue(QString::fromStdString(key), value.getQString());
  settings.sync();
}

void newWrite(const QString &file, const std::string &key,
              const TFilePath &value) {
  std::unique_ptr<TKeyValueStore> settings =
      TKeyValueStore::open(TFilePath(file.toStdWString()));
  settings->setStringValue(key, value.getWideString());
  settings->sync();
}

const std::vector<std::string> kKeys = {
    "TOONZROOT", "TOONZPROFILES", "TOONZCONFIG", "comma", "commas",
    "quoted", "quotedcomma", "backslash", "escapes", "unicode", "percent",
    "spaces", "empty", "atstring", "semicolon", "hash", "equals",
    "Group/inner", "group/inner", "missing", "Section/key", "a/b/c",
    "list", "list/size", "list/1/name", "General/x", "%General/x"};

// Ini files as people and programs leave them.
const char *const kHandWritten[] = {
    "[General]\n"
    "TOONZROOT=/Users/me/Library/OpenToonz/stuff\n"
    "TOONZPROFILES=/a,b/profiles\n"
    "comma=/path/with,comma\n"
    "commas=a, b, c\n"
    "quoted=\"/path/with,comma\"\n"
    "quotedcomma=\"a\", \"b\"\n"
    "backslash=C:\\\\Users\\\\me\\\\stuff\n"
    "escapes=tab\\there\\nnewline\\x41\\x00e9\n"
    "unicode=/Users/\xC3\xA9t\xC3\xA9/caf\xC3\xA9/\xE6\x97\xA5\xE6\x9C\xAC\n"
    "percent=100%25 sure\n"
    "spaces=   padded   \n"
    "empty=\n"
    "atstring=@String(/x,y)\n"
    "semicolon=a;b ; c\n"
    "hash=a#b\n"
    "equals=a=b\n"
    "\n[Group]\ninner=g1\n"
    "\n[group]\ninner=g2\n"
    "\n[Section]\nkey=\"/s p a c e\"\n"
    "\n[a]\nb\\c=deep\n"
    "\n[list]\n1\\name=first\nsize=1\n",
    // no [General], CRLF, a BOM
    "\xEF\xBB\xBFTOONZROOT=/crlf/root\r\nTOONZCONFIG=x,y\r\n",
    // a value spread over a quoted string with escapes
    "[General]\nTOONZROOT=\"/a\\\"b\\\"/c\"\nunicode=\\x65e5\\x672c\n",
    "",
};

const std::vector<std::wstring> kValues = {
    L"/Users/me/Library/OpenToonz/stuff",
    L"/path/with,comma",
    L"/path/with \"quotes\"",
    L"/caf\u00e9/\u00c9t\u00e9/\u65e5\u672c/\U0001F600",
    L"/back\\slash",
    L"  padded  ",
    L"a;b#c=d%e",
    L"",
};

// true: the store without Qt (TKeyValueStore::openIni), false: the desktop's
class TKeyValueStoreQt : public ::testing::TestWithParam<bool> {
  TKeyValueStore::Factory m_previous = nullptr;

protected:
  void SetUp() override {
    if (GetParam())
      m_previous = TKeyValueStore::setFactory(&TKeyValueStore::openIni);
  }
  void TearDown() override {
    if (GetParam()) TKeyValueStore::setFactory(m_previous);
  }
  QTemporaryDir dir;
  QString path(const QString &name) { return dir.path() + "/" + name; }
};

}  // namespace

TEST_P(TKeyValueStoreQt, ReadsAsTheOldCodeDid) {
  ASSERT_TRUE(dir.isValid());
  int n = 0, nonEmpty = 0;
  std::vector<QString> files;
  for (const char *text : kHandWritten) {
    QString f = path(QString("hand%1.ini").arg(n++));
    writeAll(f, QByteArray(text));
    files.push_back(f);
  }
  // and files QSettings wrote itself
  for (const std::wstring &v : kValues) {
    QString f = path(QString("qt%1.ini").arg(n++));
    {
      QSettings s(f, QSettings::IniFormat);
      for (const std::string &k : kKeys)
        s.setValue(QString::fromStdString(k), QString::fromStdWString(v));
    }
    files.push_back(f);
  }
  for (const QString &f : files)
    for (const std::string &k : kKeys) {
      std::wstring a = oldRead(f, k), b = newRead(f, k);
      EXPECT_EQ(a, b) << f.toStdString() << " " << k;
      if (!a.empty()) ++nonEmpty;
    }
  EXPECT_GT(nonEmpty, 100);
  // the files were only read
  for (int i = 0; i < 4; ++i)
    EXPECT_EQ(readAll(files[i]), QByteArray(kHandWritten[i]));
}

TEST_P(TKeyValueStoreQt, WritesTheSameBytes) {
  ASSERT_TRUE(dir.isValid());
  int n = 0;
  std::vector<QByteArray> starts;
  for (const char *text : kHandWritten) starts.push_back(QByteArray(text));
  starts.push_back(QByteArray());  // no file at all
  for (const QByteArray &start : starts)
    for (const std::wstring &v : kValues)
      for (const std::string key : {"TOONZROOT", "OPENTOONZROOT", "Group/inner",
                                    "a/b/c"}) {
        QString a = path(QString("a%1.ini").arg(n));
        QString b = path(QString("b%1.ini").arg(n));
        ++n;
        if (!start.isNull()) {
          writeAll(a, start);
          writeAll(b, start);
        }
        // QSettings loses what is beyond U+FFFF in a UTF-8 file, which this
        // one is by its mark; the store without Qt does not
        if (GetParam() && start.startsWith("\xEF\xBB\xBF") &&
            v.find(L'\U0001F600') != std::wstring::npos)
          continue;
        oldWrite(a, key, TFilePath(v));
        newWrite(b, key, TFilePath(v));
        EXPECT_EQ(readAll(a).toStdString(), readAll(b).toStdString())
            << n << " " << key;
      }
  EXPECT_GT(n, 150);
}

// --- typed values (step 15b) ---------------------------------------------

namespace {

typedef TKeyValueStore::ValueType VT;

// One write, done the way Preferences did it before step 15 (QSettings with
// a QVariant of the type) and through the store.
struct TypedWrite {
  std::string key;
  std::function<void(QSettings &)> old;
  std::function<void(TKeyValueStore &)> store;
};

std::vector<TypedWrite> typedWrites() {
  std::vector<TypedWrite> w;
  for (int v : {0, -1, 80, 2147483647, -2147483647 - 1})
    w.push_back({"intKey",
                 [v](QSettings &s) { s.setValue("intKey", v); },
                 [v](TKeyValueStore &s) { s.setIntValue("intKey", v); }});
  for (double v : {0.0, -0.0, 0.1, 1e-7, 2.5, 123456789.125, 1.0 / 3.0,
                   1e300, -4.9e-324, 6.0})
    w.push_back(
        {"group/doubleKey",
         [v](QSettings &s) { s.setValue("group/doubleKey", v); },
         [v](TKeyValueStore &s) { s.setDoubleValue("group/doubleKey", v); }});
  for (QSize v : {QSize(80, 45), QSize(0, 0), QSize(-5, 7), QSize(401, 9),
                  QSize(-1, -1)})
    w.push_back({"iconSize",
                 [v](QSettings &s) { s.setValue("iconSize", v); },
                 [v](TKeyValueStore &s) {
                   s.setSizeValue("iconSize", TDimension(v.width(), v.height()));
                 }});
  const std::vector<TKeyValueStore::StringMap> maps = {
      {},
      {{L"Monitor 1", L"/a/b c.cube"}},
      {{L"", L""},
       {L"モニター", L"C:\\x\\名前;a,b%c"},
       {L"a/b\\c;d,e%f", L"\"q\" \U0001F3A8"},
       {L"z", L"line\nbreak"}},
      // a null string, as a path field left empty gives it
      {{L"Any Monitor", std::nullopt}, {L"other", L""}}};
  for (const auto &m : maps)
    w.push_back({"colorCalibrationLutPaths",
                 [m](QSettings &s) {
                   QMap<QString, QVariant> q;  // as Preferences built it
                   for (const auto &e : m)
                     q.insert(QString::fromStdWString(e.first),
                              e.second ? QString::fromStdWString(*e.second)
                                       : QString());
                   s.setValue("colorCalibrationLutPaths", q);
                 },
                 [m](TKeyValueStore &s) {
                   s.setStringMapValue("colorCalibrationLutPaths", m);
                 }});
  // an array as Preferences wrote its level formats: remove, then
  // beginWriteArray with the size and one group per element
  w.push_back({"levelFormats",
               [](QSettings &s) {
                 s.remove("levelFormats");
                 s.beginWriteArray("levelFormats", 2);
                 for (int i = 0; i < 2; ++i) {
                   s.setArrayIndex(i);
                   s.setValue("name", QString::fromUtf8(i ? "b, \xe5\xbd\xa2" : "a"));
                   s.setValue("regexp", "..*\\.psd");
                   s.setValue("priority", i + 1);
                   s.setValue("dpi", 72.5 + i);
                   s.setValue("premultiply", int(i == 0));
                 }
                 s.endArray();
               },
               [](TKeyValueStore &s) {
                 s.remove("levelFormats");
                 s.setIntValue("levelFormats/size", 2);
                 for (int i = 0; i < 2; ++i) {
                   const std::string p =
                       "levelFormats/" + std::to_string(i + 1) + "/";
                   s.setStringValue(p + "name",
                                    i ? L"b, \u5f62" : L"a");
                   s.setStringValue(p + "regexp", L"..*\\.psd");
                   s.setIntValue(p + "priority", i + 1);
                   s.setDoubleValue(p + "dpi", 72.5 + i);
                   s.setIntValue(p + "premultiply", int(i == 0));
                 }
               }});
  w.push_back({"levelFormats (removed)",
               [](QSettings &s) { s.remove("levelFormats"); },
               [](TKeyValueStore &s) { s.remove("levelFormats"); }});
  w.push_back({"Group (removed)",
               [](QSettings &s) { s.remove("Group"); },
               [](TKeyValueStore &s) { s.remove("Group"); }});
  return w;
}

// A file with values of every kind, as QSettings and people leave them.
QByteArray typedFile(const QString &path) {
  {
    QSettings s(path, QSettings::IniFormat);
    s.setValue("int", 42);
    s.setValue("double", 2.5);
    s.setValue("bool", true);
    s.setValue("size", QSize(80, 45));
    QVariantMap map;
    map[""]                        = "empty key";
    map["int"]                     = 5;
    map["double"]                  = 2.5;
    map["bool"]                    = true;
    map[QString::fromUtf8("\xe6\x97\xa5")] = QVariant();
    map["list"]                    = QStringList{"x", "y"};
    s.setValue("map", map);
    s.setValue("color", QColor(10, 20, 30, 40));
    s.setValue("list1", QStringList{"only"});
    s.setValue("list2", QStringList{"a", "b"});
    s.beginWriteArray("levelFormats", 1);
    s.setArrayIndex(0);
    s.setValue("name", "only a name");
    s.endArray();
  }
  QByteArray bytes = readAll(path);
  bytes +=
      "\n[text]\n"
      "true=true\nTRUE=TRUE\nyes=yes\nzero=0\none=1\nempty=\nspace= \n"
      "padded=\" 42 \"\nhex=0x10\nfrac=1.5\nexp=1e3\nneg=-0\nnan=nan\n"
      "inf=inf\nwords=a b c d\nsize=@Size(3 4)\nbadsize=@Size(abc)\n"
      "at=@@at\nnested/x=1\n";
  writeAll(path, bytes);
  return bytes;
}

const std::vector<std::string> kTypedKeys = {
    "int", "double", "bool", "size", "map", "color", "list1", "list2",
    "levelFormats/size", "levelFormats/1/name", "levelFormats/1/dpi",
    "text/true", "text/TRUE", "text/yes", "text/zero", "text/one",
    "text/empty", "text/space", "text/padded", "text/hex", "text/frac",
    "text/exp", "text/neg", "text/nan", "text/inf", "text/words",
    "text/size", "text/badsize", "text/at", "text/nested/x", "missing",
    "text/missing"};

std::string described(double v) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.17g", v);
  return buf;
}

}  // namespace

TEST_P(TKeyValueStoreQt, TypedValuesAreWrittenAsQSettingsWritesThem) {
  ASSERT_TRUE(dir.isValid());
  std::vector<QByteArray> starts;
  for (const char *text : kHandWritten) starts.push_back(QByteArray(text));
  starts.push_back(typedFile(path("typed_start.ini")));
  starts.push_back(QByteArray());  // no file at all
  int n = 0;
  for (const QByteArray &start : starts)
    for (const TypedWrite &write : typedWrites()) {
      QString a = path(QString("ta%1.ini").arg(n));
      QString b = path(QString("tb%1.ini").arg(n));
      ++n;
      if (!start.isNull()) {
        writeAll(a, start);
        writeAll(b, start);
      }
      {
        QSettings s(a, QSettings::IniFormat);
        write.old(s);
      }
      {
        std::unique_ptr<TKeyValueStore> s =
            TKeyValueStore::open(TFilePath(b.toStdWString()));
        write.store(*s);
      }
      EXPECT_EQ(readAll(a).toStdString(), readAll(b).toStdString())
          << n << " " << write.key;
    }
  EXPECT_GT(n, 150);
}

TEST_P(TKeyValueStoreQt, AFileInUtf8IsAsQSettingsHasIt) {
  ASSERT_TRUE(dir.isValid());
  const QString a = path("utf8_a.ini"), b = path("utf8_b.ini");
  const std::wstring text = L"\u6f22\u5b57, \"\u00e9\"\nand \u65e5; =\\";
  {
    QSettings s(a, QSettings::IniFormat);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    s.setIniCodec("UTF-8");
#endif
    s.beginWriteArray("History");
    s.setArrayIndex(0);
    s.setValue("Source", QString::fromStdWString(text));
    s.endArray();
  }
  {
    std::unique_ptr<TKeyValueStore> s =
        TKeyValueStore::open(TFilePath(b.toStdWString()));
    s->useUtf8();
    s->setStringValue("History/1/Source", text);
    s->setIntValue("History/size", 1);
  }
  EXPECT_EQ(readAll(a).toStdString(), readAll(b).toStdString());
  EXPECT_TRUE(readAll(b).contains("\xe6\xbc\xa2")) << "as it is";
  std::unique_ptr<TKeyValueStore> s =
      TKeyValueStore::open(TFilePath(a.toStdWString()));
  s->useUtf8();
  EXPECT_EQ(s->stringValue("History/1/Source"), text);
  s.reset();
  if (!GetParam()) return;
  // beyond U+FFFF, which QSettings has only until it reads its file again
  for (int i = 0; i < 2; ++i) {
    s = TKeyValueStore::open(TFilePath(b.toStdWString()));
    s->useUtf8();
    if (i) EXPECT_EQ(s->stringValue("face"), L"a\U0001f600b");
    s->setStringValue("face", L"a\U0001f600b");
    s.reset();
  }
}

TEST_P(TKeyValueStoreQt, TypedValuesAreReadAsQVariantConvertsThem) {
  ASSERT_TRUE(dir.isValid());
  const QString file = path("typed.ini");
  const QByteArray bytes = typedFile(file);
  QSettings q(file, QSettings::IniFormat);
  std::unique_ptr<TKeyValueStore> s =
      TKeyValueStore::open(TFilePath(file.toStdWString()));
  int checked = 0;
  for (const std::string &key : kTypedKeys) {
    if (GetParam() && key == "color") {  // only Qt can read one
      ++checked;
      continue;
    }
    const QString k  = QString::fromStdString(key);
    const QVariant v = q.value(k);
    const bool has   = q.contains(k);
    ASSERT_EQ(s->contains(key), has) << key;
    const std::pair<VT, int> types[] = {
        {VT::Bool, QMetaType::Bool},     {VT::Int, QMetaType::Int},
        {VT::Double, QMetaType::Double}, {VT::String, QMetaType::QString},
        {VT::Size, QMetaType::QSize},    {VT::StringMap, QMetaType::QVariantMap}};
    for (const auto &type : types)
      EXPECT_EQ(s->canConvert(key, type.first), has && v.canConvert(type.second))
          << key << " " << type.second;
    for (bool d : {false, true})
      EXPECT_EQ(s->boolValue(key, d), q.value(k, d).toBool()) << key;
    for (int d : {0, -7})
      EXPECT_EQ(s->intValue(key, d), q.value(k, d).toInt()) << key;
    for (double d : {0.0, 0.25}) {
      const double expected = q.value(k, d).toDouble();
      EXPECT_EQ(described(s->doubleValue(key, d)), described(expected)) << key;
    }
    const QSize size = q.value(k, QSize(8, 9)).toSize();
    EXPECT_EQ(s->sizeValue(key, TDimension(8, 9)),
              TDimension(size.width(), size.height()))
        << key;
    EXPECT_EQ(s->stringValue(key, L"d"),
              q.value(k, QString("d")).toString().toStdWString())
        << key;
    const QVariantMap map = v.toMap();
    const TKeyValueStore::StringMap got = s->stringMapValue(key);
    ASSERT_EQ(got.size(), (size_t)map.size()) << key;
    for (auto it = map.begin(); it != map.end(); ++it) {
      const QString value = it.value().toString();
      const std::optional<std::wstring> &mine = got.at(it.key().toStdWString());
      EXPECT_EQ(mine.has_value(), !value.isNull()) << key;
      if (mine) EXPECT_EQ(*mine, value.toStdWString()) << key;
    }
    ++checked;
  }
  EXPECT_EQ(checked, (int)kTypedKeys.size());
  for (const char *group : {"levelFormats", "text", "text/nested", "General",
                            "int", "map", "missing", "levelFormats/1"}) {
    const QString g   = QString::fromUtf8(group);
    const int slash   = g.lastIndexOf('/');
    if (slash >= 0) q.beginGroup(g.left(slash));
    const bool expected = q.childGroups().contains(g.mid(slash + 1));
    if (slash >= 0) q.endGroup();
    EXPECT_EQ(s->containsGroup(group), expected) << group;
  }
  EXPECT_TRUE(s->containsGroup("levelFormats"));
  EXPECT_TRUE(s->containsGroup("text/nested"));
  // only read
  s.reset();
  EXPECT_EQ(readAll(file), bytes);
}

// Files of pieces that mean something to QSettings in any order: every value
// is read alike, and the file is the same after a value is set or removed.
TEST_P(TKeyValueStoreQt, AnyFileIsAsQSettingsHasIt) {
  ASSERT_TRUE(dir.isValid());
  static const std::vector<QByteArray> kPieces = {"[",
                                                  "]",
                                                  "=",
                                                  ";",
                                                  ",",
                                                  "\"",
                                                  "\\",
                                                  " ",
                                                  "\t",
                                                  "\n",
                                                  "\n",
                                                  "\n",
                                                  "\r",
                                                  "\r\n",
                                                  "%",
                                                  "%41",
                                                  "%U",
                                                  "%U65e5",
                                                  "%zz",
                                                  "@",
                                                  "@@",
                                                  ")",
                                                  "(",
                                                  "@Size(",
                                                  "@Size(3 4)",
                                                  "@Size( 3 04)",
                                                  "@Rect(1 2 3 4)",
                                                  "@Point(1 2)",
                                                  "@String(a)",
                                                  "@ByteArray(1\xc3\xa9)",
                                                  "@Invalid()",
                                                  "x",
                                                  "\\x",
                                                  "\\x41",
                                                  "\\x65e5g",
                                                  "\\101",
                                                  "\\0",
                                                  "\\n",
                                                  "\\\n",
                                                  "7",
                                                  "a",
                                                  "key=",
                                                  "k=1\n",
                                                  "k/z = 2.50 \n",
                                                  "a\\b=true\n",
                                                  "l=a, \"b, c\" ,@x\n",
                                                  "\n[General]\n",
                                                  "\n[%General]\n",
                                                  "\n[group]\n",
                                                  "\n[ G%20h ]\n",
                                                  "\n[group]\n",
                                                  "\xc3\xa9",
                                                  "\xff",
                                                  "\"q\"",
                                                  "=-12",
                                                  "99999999999",
                                                  "1e3",
                                                  "\x01",
                                                  "\x7f"};
  std::mt19937 random(20261229);
  auto pick    = [&random](size_t n) { return size_t(random() % n); };
  int compared = 0;
  for (int n = 0; n < 6000 && !HasFailure(); ++n) {
    QByteArray start;
    if (pick(20) == 0) start = "\xef\xbb\xbf";
    for (size_t i = pick(40); i; --i) start += kPieces[pick(kPieces.size())];
    const QString a = path(QString("fa%1.ini").arg(n));
    const QString b = path(QString("fb%1.ini").arg(n));
    writeAll(a, start);
    writeAll(b, start);
    SCOPED_TRACE(start.toPercentEncoding(" []=;,()@\"\\").toStdString());
    const bool isUtf8 = n % 3 == 0;
    {
      QSettings q(a, QSettings::IniFormat);
      std::unique_ptr<TKeyValueStore> s =
          TKeyValueStore::open(TFilePath(b.toStdWString()));
      if (isUtf8) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        q.setIniCodec("UTF-8");
#endif
        s->useUtf8();
      }
      std::vector<std::string> keys;
      for (const QString &k : q.allKeys()) keys.push_back(k.toStdString());
      EXPECT_EQ(s->allKeys(), keys);
      for (const std::string &key : keys) {
        const QString k = QString::fromStdString(key);
        // QSettings takes "a//b" for "a/b" when it is asked, not when it reads
        if (k.isEmpty() || !q.contains(k) || k.contains("//") ||
            k.startsWith('/') || k.endsWith('/'))
          continue;
        SCOPED_TRACE(key);
        const QVariant v = q.value(k);
        EXPECT_EQ(s->stringValue(key, L"d"), v.toString().toStdWString());
        EXPECT_EQ(s->boolValue(key, true), v.toBool());
        EXPECT_EQ(s->intValue(key, 5), v.toInt());
        EXPECT_EQ(described(s->doubleValue(key, 5)), described(v.toDouble()));
        const QSize size = v.toSize();
        EXPECT_EQ(s->sizeValue(key, TDimension(1, 2)),
                  TDimension(size.width(), size.height()));
        EXPECT_EQ(s->canConvert(key, VT::Int), v.canConvert(QMetaType::Int));
        EXPECT_EQ(s->canConvert(key, VT::Size), v.canConvert(QMetaType::QSize));
        EXPECT_EQ(s->canConvert(key, VT::String),
                  v.canConvert(QMetaType::QString));
        ++compared;
      }
      if (pick(3)) {
        QByteArray value;
        for (size_t i = pick(6); i; --i) value += kPieces[pick(kPieces.size())];
        const QString text = QString::fromLatin1(value);
        q.setValue("group/new", text);
        s->setStringValue("group/new", text.toStdWString());
      }
      if (pick(3) == 0) q.remove("a"), s->remove("a");
      if (pick(2)) {
        const double v = std::ldexp(double(random()), int(pick(140)) - 100);
        q.setValue("v", v);
        s->setDoubleValue("v", v);
      }
    }
    EXPECT_EQ(readAll(a).toStdString(), readAll(b).toStdString());
    QFile::remove(a);
    QFile::remove(b);
  }
  EXPECT_GT(compared, 5000);
}

// Two programs with the same file: each keeps what the other has set.
TEST_P(TKeyValueStoreQt, WhatAnotherHasSetMeanwhileStays) {
  ASSERT_TRUE(dir.isValid());
  const TFilePath file(path("folder/shared.ini").toStdWString());
  std::unique_ptr<TKeyValueStore> one = TKeyValueStore::open(file);
  std::unique_ptr<TKeyValueStore> two = TKeyValueStore::open(file);
  EXPECT_FALSE(one->contains("a"));
  EXPECT_FALSE(two->contains("a"));
  one->setIntValue("a", 1);
  one->setIntValue("g/x", 1);
  one->sync();
  two->setIntValue("b", 2);
  two->sync();
  one->remove("g");
  one->sync();
  EXPECT_EQ(readAll(path("folder/shared.ini")), "[General]\na=1\nb=2\n");
}

INSTANTIATE_TEST_SUITE_P(Stores, TKeyValueStoreQt, ::testing::Bool(),
                         [](const ::testing::TestParamInfo<bool> &info) {
                           return info.param ? "WithoutQt" : "WithQt";
                         });

namespace {

using nexttoonz_test::MemoryKeyValueStore;

MemoryKeyValueStore::Values memory;
std::vector<std::wstring> opened;
std::vector<std::string> asked;

class MemoryStore final : public MemoryKeyValueStore {
public:
  MemoryStore() : MemoryKeyValueStore(memory) {}
  std::wstring stringValue(const std::string &key,
                           const std::wstring &defaultValue) const override {
    asked.push_back(key);
    return MemoryKeyValueStore::stringValue(key, defaultValue);
  }
};

std::unique_ptr<TKeyValueStore> openMemory(const TFilePath &path) {
  opened.push_back(path.getWideString());
  return std::unique_ptr<TKeyValueStore>(new MemoryStore());
}

}  // namespace

#ifndef _WIN32
TEST(TEnvKeyValueStore, SystemVariablesGoThroughTheInjectedStore) {
  memory.clear();
  opened.clear();
  asked.clear();
  TKeyValueStore::Factory previous = TKeyValueStore::setFactory(&openMemory);
  const std::string prefix = TEnv::getSystemVarPrefix();
  memory[prefix + "CONFIG"] = L"/injected/config";

  EXPECT_EQ(TEnv::getSystemVarStringValue(prefix + "CONFIG"),
            "/injected/config");
  EXPECT_EQ(TEnv::getSystemVarPathValue(prefix + "CONFIG"),
            TFilePath("/injected/config"));
  ASSERT_FALSE(opened.empty());
  EXPECT_NE(opened.back().find(L"SystemVar.ini"), std::wstring::npos);
  EXPECT_EQ(asked.back(), prefix + "CONFIG");

#ifdef LINUX
  // the stuff folder's root is written through the store too: with a stuff
  // folder already in place and no root in the ini, initUserStuffDir writes
  // the root (EnvGlobals::getSystemVarFile follows $HOME)
  QTemporaryDir home;
  ASSERT_TRUE(home.isValid());
  QByteArray oldHome = qgetenv("HOME");
  qputenv("HOME", home.path().toLocal8Bit());
  QString stuff = home.path() + "/.config/" +
                  QString::fromStdString(TEnv::getApplicationName()) +
                  "/stuff";
  ASSERT_TRUE(QDir().mkpath(stuff));
  memory.clear();
  opened.clear();
  TEnv::initUserStuffDir();
  qputenv("HOME", oldHome);
  EXPECT_EQ(MemoryKeyValueStore::text(memory, TEnv::getRootVarName()),
            stuff.toStdWString());
  EXPECT_TRUE(QFile::exists(home.path() + "/.config/" +
                            QString::fromStdString(TEnv::getApplicationName()) +
                            "/SystemVar.ini") == false);
#endif

  TKeyValueStore::setFactory(previous);
}
#endif
