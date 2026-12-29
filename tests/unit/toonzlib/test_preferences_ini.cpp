// preferences.ini as Preferences reads and writes it (step 15a of
// doc/nexttoonz_core_noqt.md): the pinned bytes that step 15 must keep
// while Preferences moves from QSettings to the injected key-value store.
//
// Preferences is a process-wide singleton that writes its file when the
// process ends, so every case runs this test binary again as a probe
// (--preferences-probe, see main() in toonzlib_test_main.cpp) on a small
// stuff folder of its own: the probe opens Preferences there, writes what
// it read (a text dump), does one action (nothing, set every item to the
// value it has, or a fixed set of edits) and exits. The test compares the
// dump and the preferences.ini left behind with the pinned files in
// data/preferences/, one set per platform (some defaults differ: the
// interface font, the menu icons, macOS's shm items).
//
// NEXTTOONZ_PREFERENCES_WRITE=1 writes the files of this platform instead
// of comparing (only to pin them again, with Fixtures-Update).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tsystem.h"
#include "timage_io.h"
#include "tunit.h"
#include "toonz/preferences.h"
#include "toonz/preferencesitem.h"
#include "tkeyvaluestore.h"

#include "../tnzcore/memory_key_value_store.h"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QSize>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

// --- the dump ------------------------------------------------------------

std::string escaped(const QString &s) {
  std::string out;
  for (char c : s.toStdString()) {
    switch (c) {
    case '\\': out += "\\\\"; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:
      if ((unsigned char)c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "\\x%02x", (unsigned char)c);
        out += buf;
      } else
        out += c;
    }
  }
  return out;
}

std::string number(double v) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.17g", v);
  return buf;
}

bool isDefined(Preferences *p, PreferencesItemId id) {
  return p->hasItem(id);
}

const char *typeName(QMetaType::Type type) {
  switch (type) {
  case QMetaType::Bool: return "bool";
  case QMetaType::Int: return "int";
  case QMetaType::Double: return "double";
  case QMetaType::QString: return "string";
  case QMetaType::QColor: return "color";
  case QMetaType::QSize: return "size";
  case QMetaType::QVariantMap: return "map";
  default: return "?";
  }
}

std::string levelFormatText(const Preferences::LevelFormat &lf) {
  const LevelOptions &o = lf.m_options;
  std::ostringstream os;
  os << escaped(QString::fromStdWString(lf.m_name)) << " | "
     << escaped(QString::fromStdWString(lf.m_pathFormat))
     << " | priority " << lf.m_priority << " | dpiPolicy " << int(o.m_dpiPolicy)
     << " dpi " << number(o.m_dpi) << " subsampling " << o.m_subsampling
     << " antialias " << o.m_antialias << " premultiply " << o.m_premultiply
     << " whiteTransp " << o.m_whiteTransp << " colorSpaceGamma "
     << number(o.m_colorSpaceGamma);
  return os.str();
}

std::string dump(Preferences *p) {
  std::ostringstream os;
  for (int i = 0; i < PreferencesItemCount; ++i) {
    const PreferencesItemId id = PreferencesItemId(i);
    if (!isDefined(p, id)) continue;
    const PreferencesItem item = p->getItem(id);
    os << item.idString.toStdString() << '\t' << typeName(item.type) << '\t';
    switch (item.type) {
    case QMetaType::Bool: os << (p->getBoolValue(id) ? "true" : "false"); break;
    case QMetaType::Int: os << p->getIntValue(id); break;
    case QMetaType::Double: os << number(p->getDoubleValue(id)); break;
    case QMetaType::QString: os << escaped(p->getStringValue(id)); break;
    case QMetaType::QColor: {
      const TPixel c = p->getColorValue(id);
      os << int(c.r) << ' ' << int(c.g) << ' ' << int(c.b) << ' ' << int(c.m);
      break;
    }
    case QMetaType::QSize: {
      const TDimension d = p->getSizeValue(id);
      os << d.lx << ' ' << d.ly;
      break;
    }
    case QMetaType::QVariantMap: {
      const QVariantMap map = item.value.toMap();
      os << map.size();
      for (auto it = map.begin(); it != map.end(); ++it)
        os << " [" << escaped(it.key()) << "]=["
           << escaped(it.value().toString()) << ']';
      break;
    }
    default: os << '?';
    }
    os << '\n';
  }
  os << "levelFormats\t" << p->levelFormatsCount() << '\n';
  for (int i = 0; i < p->levelFormatsCount(); ++i)
    os << "levelFormat " << i << '\t' << levelFormatText(p->levelFormat(i))
       << '\n';
  QStringList languages = p->getLanguageList(), styles = p->getStyleSheetList();
  languages.sort();
  styles.sort();
  os << "languages\t" << escaped(languages.join(" | ")) << '\n';
  os << "styleSheets\t" << escaped(styles.join(" | ")) << '\n';
  const QMap<int, QString> rooms = p->getRoomMap();
  os << "rooms\t" << escaped(QStringList(rooms.values()).join(" | ")) << '\n';
  os << "currentLanguage\t" << escaped(p->getCurrentLanguage()) << '\n';
  // what the items' callbacks set elsewhere
  for (const char *measure : {"length", "length.x", "fxLength", "camera.lx"}) {
    const TMeasure *m = TMeasureManager::instance()->get(measure);
    os << "unit " << measure << '\t'
       << (m ? ::to_string(m->getCurrentUnit()->getDefaultExtension()) : "-")
       << '\n';
  }
  const TPixel32 bg = TImageWriter::getBackgroundColor();
  os << "imageWriterBackground\t" << int(bg.r) << ' ' << int(bg.g) << ' '
     << int(bg.b) << ' ' << int(bg.m) << '\n';
  return os.str();
}

// --- the actions ---------------------------------------------------------

// Every item set to the value it has: every key gets written.
void rewrite(Preferences *p) {
  for (int i = 0; i < PreferencesItemCount; ++i) {
    const PreferencesItemId id = PreferencesItemId(i);
    if (!isDefined(p, id)) continue;
    p->setValue(id, p->getItem(id).value);
  }
}

// The strings QSettings escapes in its own way.
const QStringList &edgeStrings() {
  static const QStringList strings = {
      QString::fromUtf8("with space"),
      QString::fromUtf8("semi;colon"),
      QString::fromUtf8("comma, here"),
      QString::fromUtf8("100% sure %25"),
      QString::fromUtf8("back\\slash\\path\\"),
      QString::fromUtf8("C:\\Users\\名前\\ドキュメント\\レイアウト"),
      QString::fromUtf8("/Users/x/项目 文件/a;b,c%d/e\\f"),
      QString::fromUtf8("\"quoted\""),
      QString::fromUtf8("trailing space "),
      QString::fromUtf8(" leading space"),
      QString::fromUtf8(""),
      QString::fromUtf8("@at start"),
      QString::fromUtf8("tab\tinside"),
      QString::fromUtf8("line\nbreak"),
      QString::fromUtf8("=equals=; #hash [bracket]"),
      QString::fromUtf8("emoji 🎨 中文 日本語 한국어"),
      QString::fromUtf8("'single' and \"double\", mixed"),
  };
  return strings;
}

void edit(Preferences *p) {
  static const double doubles[] = {0.1, 1e-7, 123456789.125, 2.5, 6.0,
                                   1.0 / 3.0};
  static const QColor colors[]  = {QColor(0, 0, 0, 0), QColor(255, 255, 255, 255),
                                  QColor(1, 2, 3, 4), QColor(128, 64, 32, 200)};
  // The value of an item comes from its index as it was when the files were
  // pinned with QSettings: an item added since (from upstream) leaves the
  // values of the others as they were, so that their pinned bytes are still
  // the ones QSettings wrote.
  int added = 0;
  for (int id_ = 0; id_ < PreferencesItemCount; ++id_) {
    const PreferencesItemId id = PreferencesItemId(id_);
    const int i                = id_ - added;
    if (id == syncSceneAndLevelView) ++added;  // a bool: not from i
    if (!isDefined(p, id)) continue;
    const PreferencesItem item = p->getItem(id);
    switch (item.type) {
    case QMetaType::Bool: p->setValue(id, !p->getBoolValue(id)); break;
    case QMetaType::Int: {
      const qint64 lo = item.min.toInt(), hi = item.max.toInt();
      const int value =
          hi >= lo ? int(lo + (qint64(i) * 37) % (hi - lo + 1)) : 1000 + i;
      p->setValue(id, value);
      break;
    }
    case QMetaType::Double:
      p->setValue(id, doubles[i % (sizeof doubles / sizeof doubles[0])]);
      break;
    case QMetaType::QString: {
      QString value = edgeStrings()[i % edgeStrings().size()];
      // What Preferences checks or derives keeps a value it accepts, so
      // that reading the file back changes nothing: the units (their
      // callbacks look them up; pixelsOnly copies the current ones into the
      // old ones), the room, style sheet and language (reset to the first
      // or the default ones when unknown).
      if (id == linearUnits || id == oldUnits) value = "cm";
      if (id == cameraUnits || id == oldCameraUnits) value = "field";
      if (id == CurrentRoomChoice) value = "Default";
      if (id == CurrentStyleSheetName) value = "Dark";
      if (id == CurrentLanguageName) value = "japanese";
      p->setValue(id, value);
      break;
    }
    case QMetaType::QColor:
      p->setValue(id, colors[i % 4]);
      break;
    case QMetaType::QSize:
      p->setValue(id, QSize(401, 9));
      break;
    default:
      break;
    }
  }
  p->setColorCalibrationLutPath("Monitor 1", edgeStrings()[6]);
  p->setColorCalibrationLutPath(QString::fromUtf8("モニター 2"), "/a/b c.cube");
  p->setColorCalibrationLutPath("a/b\\c;d,e%f", edgeStrings()[3]);
  p->setColorCalibrationLutPath("", "");

  Preferences::LevelFormat custom(
      QString::fromUtf8("日本語 形式, 1").toStdWString());
  custom.m_pathFormat = L".+\\\\scan\\\\[^/]*_v[0-9]+\\.TIF";
  custom.m_priority                   = 3;
  custom.m_options.m_dpiPolicy        = LevelOptions::DP_CustomDpi;
  custom.m_options.m_dpi              = 72.5;
  custom.m_options.m_subsampling      = 2;
  custom.m_options.m_antialias        = 30;
  custom.m_options.m_premultiply      = true;
  custom.m_options.m_whiteTransp      = true;
  custom.m_options.m_colorSpaceGamma  = 1.8;
  p->addLevelFormat(custom);
  Preferences::LevelFormat other(L"100% other; format");
  other.m_pathFormat = L".*%.*";
  p->addLevelFormat(other);
  for (int i = 0; i < p->levelFormatsCount(); ++i)
    if (p->levelFormat(i).m_pathFormat == L"..*\\.psd") {
      p->removeLevelFormat(i);
      break;
    }
}

// --- the test side -------------------------------------------------------

std::string platform() {
#if defined(MACOSX)
  return "macos";
#elif defined(LINUX)
  return "linux";
#else
  return "";
#endif
}

TFilePath dataDir() {
  return TFilePath(QString::fromUtf8(NEXTTOONZ_TOONZLIB_DATA_DIR).toStdWString()) +
         "preferences";
}

std::string readFile(const TFilePath &path) {
  std::ifstream in(::to_string(path.getWideString()), std::ios::binary);
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

void writeFile(const TFilePath &path, const std::string &bytes) {
  if (!TFileStatus(path.getParentDir()).doesExist())
    TSystem::mkDir(path.getParentDir());
  std::ofstream out(::to_string(path.getWideString()), std::ios::binary);
  out << bytes;
}

bool writing() { return std::getenv("NEXTTOONZ_PREFERENCES_WRITE") != nullptr; }

// A stuff folder with only what Preferences looks at: two style sheets,
// two languages, one room, the settings' template folder.
TFilePath makeStuff(const std::string &name) {
  const TFilePath stuff = nexttoonz_test::makeScratchDir(name) + "stuff";
  for (const char *dir :
       {"config/qss/Default", "config/qss/Dark", "config/loc/chinese",
        "config/loc/japanese", "profiles/layouts/rooms/Default",
        "profiles/layouts/settings"})
    TSystem::mkDir(stuff + dir);
  return stuff;
}

TFilePath personalFile(const TFilePath &stuff) {
  return stuff + "profiles/layouts" +
         TFilePath(L"settings." + TSystem::getUserName().toStdWString()) +
         "preferences.ini";
}

bool withoutQSettings = false;  // the probe's store is TKeyValueStore::openIni

// Runs the probe; returns its dump.
std::string runProbe(const TFilePath &stuff, std::string action) {
  if (withoutQSettings) action = "ini-" + action;
  const TFilePath dumpPath = stuff.getParentDir() + "dump.txt";
  QProcess probe;
  probe.setProcessChannelMode(QProcess::ForwardedChannels);
  probe.start(QCoreApplication::applicationFilePath(),
              {"--preferences-probe", stuff.getQString(),
               QString::fromStdString(action), dumpPath.getQString()});
  EXPECT_TRUE(probe.waitForFinished(120000));
  EXPECT_EQ(probe.exitStatus(), QProcess::NormalExit);
  EXPECT_EQ(probe.exitCode(), 0);
  return readFile(dumpPath);
}

// Compares (or writes) <name>.<platform>.<extension>.
void expectPinned(const std::string &actual, const std::string &name,
                  const std::string &extension) {
  const TFilePath pinned =
      dataDir() + (name + "." + platform() + "." + extension);
  if (writing()) {
    writeFile(pinned, actual);
    return;
  }
  ASSERT_TRUE(TFileStatus(pinned).doesExist())
      << ::to_string(pinned.getWideString());
  EXPECT_EQ(actual, readFile(pinned)) << ::to_string(pinned.getWideString());
}

// true: read and written without QSettings; the pinned files are the same
class PreferencesIni : public ::testing::TestWithParam<bool> {
protected:
  void TearDown() override { withoutQSettings = false; }
  void SetUp() override {
    withoutQSettings = GetParam();
    if (platform().empty()) GTEST_SKIP() << "pinned on macOS and Linux only";
  }
};

// --- Preferences through a store in memory (step 15e) -------------------

using nexttoonz_test::MemoryKeyValueStore;

MemoryKeyValueStore::Values memoryValues;
TKeyValueStore::Factory builtInStore = nullptr;

// preferences.ini in memory, typed as a store of another host would keep
// it; every other file through the built-in store
std::unique_ptr<TKeyValueStore> openMemoryPreferences(const TFilePath &path) {
  if (path.getLevelNameW() == L"preferences.ini")
    return std::unique_ptr<TKeyValueStore>(
        new MemoryKeyValueStore(memoryValues));
  return builtInStore(path);
}

void fillMemory() {
  MemoryKeyValueStore::Values &v = memoryValues;
  v["undoMemorySize"]        = 33;
  v["DefLevelDpi"]           = 72.5;
  v["DefLevelWidth"]         = 7;            // an int for a double
  v["autosaveEnabled"]       = std::wstring(L"1");
  v["show0ThickLines"]       = 0;            // an int for a bool
  v["linearUnits"]           = std::wstring(L"cm");
  v["customProjectRoot"]     = std::wstring(L"/\u9879\u76ee/a b");
  v["previewBGColor"]        = std::wstring(L"1 2 3 4");
  v["viewerBGColor"]         = std::wstring(L"255 255 255");  // issue 88
  v["iconSize"]              = TDimension(120, 70);
  v["colorCalibrationLutPaths"] = MemoryKeyValueStore::StringMap{
      {L"Any Monitor", std::wstring(L"/lut/a.cube")}, {L"cleared", std::nullopt}};
  v["DefRasterFormat"]       = TDimension(1, 2);  // cannot be read: default
  v["scanLevelType"]         = std::wstring(L"png");  // renamed key
  v["levelFormats/size"]     = 1;
  v["levelFormats/1/name"]   = std::wstring(L"memory");
  v["levelFormats/1/regexp"] = std::wstring(L".*\\.tif");
  v["levelFormats/1/priority"] = 4;
  v["levelFormats/1/dpi"]    = 300.0;
}

std::string memoryText() {
  std::ostringstream os;
  for (const auto &entry : memoryValues) {
    os << entry.first << '\t';
    const MemoryKeyValueStore::Value &v = entry.second;
    if (auto s = std::get_if<std::wstring>(&v))
      os << "text\t" << escaped(QString::fromStdWString(*s));
    else if (auto i = std::get_if<int>(&v))
      os << "int\t" << *i;
    else if (auto d = std::get_if<double>(&v))
      os << "double\t" << number(*d);
    else if (auto z = std::get_if<TDimension>(&v))
      os << "size\t" << z->lx << ' ' << z->ly;
    else if (auto m = std::get_if<MemoryKeyValueStore::StringMap>(&v)) {
      os << "map\t" << m->size();
      for (const auto &e : *m)
        os << " [" << escaped(QString::fromStdWString(e.first)) << "]="
           << (e.second ? "[" + escaped(QString::fromStdWString(*e.second)) + "]"
                        : std::string("null"));
    }
    os << '\n';
  }
  return os.str();
}

}  // namespace

namespace nexttoonz_test {

// The probe: <stuff> <action> <dump file>. See the top of the file.
int runPreferencesProbe(int argc, char **argv) {
  if (argc != 5) return 2;
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setApplicationFileName(argv[0]);
  // every system path under the given stuff folder (as -TOONZROOT does)
  TEnv::setArgPathValue("TOONZROOT", argv[2]);

  std::string action = argv[3];
  // "memory-...": preferences.ini is a store in memory (step 15e), so
  // Preferences never meets QSettings
  const bool memory = action.compare(0, 7, "memory-") == 0;
  if (memory) {
    action = action.substr(7);
    fillMemory();
    builtInStore = TKeyValueStore::setFactory(&openMemoryPreferences);
  }

  const bool ini = action.compare(0, 4, "ini-") == 0;
  if (ini) {
    action = action.substr(4);
    TKeyValueStore::setFactory(&TKeyValueStore::openIni);
  }

  Preferences *p    = Preferences::instance();
  const TFilePath out(QString::fromUtf8(argv[4]).toStdWString());
  writeFile(out, dump(p));
  if (action == "rewrite")
    rewrite(p);
  else if (action == "edit")
    edit(p);
  else if (action != "none")
    return 3;
  if (memory)
    writeFile(out.getParentDir() + TFilePath(out.getName() + "_store.txt"),
              memoryText());
  if (ini) p->save();
  return 0;  // the file is written as the singleton goes
}

}  // namespace nexttoonz_test

// No file: the defaults, nothing written; then every key written.
TEST_P(PreferencesIni, DefaultsAreWrittenAsTheyWere) {
  const TFilePath stuff = makeStuff("preferences_defaults");
  const std::string dumped = runProbe(stuff, "none");
  expectPinned(dumped, "defaults", "txt");
  EXPECT_FALSE(TFileStatus(personalFile(stuff)).doesExist());

  runProbe(stuff, "rewrite");
  expectPinned(readFile(personalFile(stuff)), "defaults", "ini");
}

// The template is copied for a new user, byte for byte, and read.
TEST_P(PreferencesIni, TheTemplateIsCopiedForANewUser) {
  const TFilePath stuff = makeStuff("preferences_template");
  const std::string tmpl = readFile(dataDir() + "legacy.input.ini");
  writeFile(stuff + "profiles/layouts/settings/preferences.ini", tmpl);
  const std::string dumped = runProbe(stuff, "none");
  // the same as reading it in place (LegacyKeysAreReadAndRewritten)
  expectPinned(dumped, "legacy", "txt");
  // the legacy level formats are rewritten in the copy
  expectPinned(readFile(personalFile(stuff)), "template", "ini");
  EXPECT_EQ(readFile(stuff + "profiles/layouts/settings/preferences.ini"),
            tmpl);
}

// Every item edited: QSettings' escaping of every kind of value, pinned.
// Read back, the file is written again byte for byte.
TEST_P(PreferencesIni, EditsAreWrittenAndReadBackByteForByte) {
  const TFilePath stuff = makeStuff("preferences_edits");
  runProbe(stuff, "edit");
  const std::string edited = readFile(personalFile(stuff));
  expectPinned(edited, "edits", "ini");

  const TFilePath again = makeStuff("preferences_edits_again");
  writeFile(personalFile(again), edited);
  expectPinned(runProbe(again, "rewrite"), "edits", "txt");
  EXPECT_EQ(readFile(personalFile(again)), edited);
}

// A file of older versions: renamed keys, the older ways of writing
// colours and sizes, the level formats of before V1.5, values that are not
// what the item's type wants.
TEST_P(PreferencesIni, LegacyKeysAreReadAndRewritten) {
  const TFilePath stuff = makeStuff("preferences_legacy");
  writeFile(personalFile(stuff), readFile(dataDir() + "legacy.input.ini"));
  expectPinned(runProbe(stuff, "rewrite"), "legacy", "txt");
  expectPinned(readFile(personalFile(stuff)), "legacy", "ini");
}

// Values QSettings wrote with types other than the items' own (as another
// program or a hand edit could leave them).
TEST_P(PreferencesIni, ValuesOfOtherTypesAreReadAsTheyWere) {
  const TFilePath stuff = makeStuff("preferences_types");
  {
    QSettings s(personalFile(stuff).getQString(), QSettings::IniFormat);
    // bool items
    s.setValue("autosaveEnabled", true);
    s.setValue("defaultViewerEnabled", "false");
    s.setValue("rasterOptimizedMemory", "TRUE");
    s.setValue("startupPopupEnabled", 2);
    s.setValue("sceneNumberingEnabled", "yes");
    s.setValue("watchFileSystemEnabled", "");
    // int items
    s.setValue("undoMemorySize", "007");
    s.setValue("taskchunksize", " 42 ");
    s.setValue("projectRoot", "0x10");
    s.setValue("pathAliasPriority", "1.5");
    s.setValue("autosavePeriod", 3.7);
    s.setValue("textureSize", "-0");
    // double items
    s.setValue("DefLevelWidth", "1e3");
    s.setValue("DefLevelHeight", 7);
    s.setValue("DefLevelDpi", " 72.25");
    s.setValue("animateToolHandleSize", "abc");
    // string items
    s.setValue("customProjectRoot", 5);
    s.setValue("ffmpegPath", QStringList{"a", "b"});
    s.setValue("rhubarbPath", QStringList{"only"});
    s.setValue("DefRasterFormat", QSize(1, 2));
    s.setValue("customHelpLink", "@@@double at");
    // colour items
    s.setValue("rasterBackgroundColor", "1 2 3 4 5");
    s.setValue("previewBGColor", "-1 0 0 256");
    s.setValue("viewerBGColor", " 1 2 3 4");
    s.setValue("tableColor", "a b c d");
    // (colours of fewer than four numbers: ColoursThatCannotBeReadKeep...)
    // the size item
    s.setValue("iconSize", QSize(0, 0));
    // the map item
    QVariantMap map;
    map[""]                         = "empty key";
    map["int"]                      = 5;
    map["double"]                   = 2.5;
    map["bool"]                     = true;
    map[QString::fromUtf8("日本")]  = QVariant();
    map["list"]                     = QStringList{"x", "y"};
    map["a/b\\c"]                   = QString::fromUtf8("väl,ue;%");
    s.setValue("colorCalibrationLutPaths", map);
    // level formats with keys missing
    s.beginWriteArray("levelFormats", 1);
    s.setArrayIndex(0);
    s.setValue("name", "only a name");
    s.endArray();
  }
  expectPinned(runProbe(stuff, "rewrite"), "types", "txt");
  expectPinned(readFile(personalFile(stuff)), "types", "ini");
}

// Another map value than a map: the default.
TEST_P(PreferencesIni, AMapItemThatIsNotAMapKeepsItsDefault) {
  const TFilePath stuff = makeStuff("preferences_notamap");
  {
    QSettings s(personalFile(stuff).getQString(), QSettings::IniFormat);
    s.setValue("colorCalibrationLutPaths", "not a map");
    s.setValue("iconSize", "not a size");
    s.setValue("iconSizeX", 33);
  }
  expectPinned(runProbe(stuff, "rewrite"), "notamap", "txt");
  expectPinned(readFile(personalFile(stuff)), "notamap", "ini");
}

// A colour of fewer than four numbers cannot be read: the item keeps its
// default (known issue 88: the program crashed). As for any value that
// cannot be converted, nothing is written when the file is read; the bad
// value stays in the file until the item is set, which writes the value
// the item has (here, the default).
TEST_P(PreferencesIni, ColoursThatCannotBeReadKeepTheirDefault) {
  const TFilePath stuff = makeStuff("preferences_colours");
  {
    QSettings s(personalFile(stuff).getQString(), QSettings::IniFormat);
    s.setValue("rasterBackgroundColor", "255 255 255");
    s.setValue("previewBGColor", "#0a141e");
    s.setValue("viewerBGColor", "");
    s.setValue("tableColor", "1 2 3");
    s.setValue("chessboardColor1", QColor(10, 20, 30, 40));
    // read as they always were (pinned in ValuesOfOtherTypes... too)
    s.setValue("chessboardColor2", "1 2 3 4 5");
    s.setValue("blankColor", "a b c d");
    s.setValue("backOnionColor", "-1 0 0 256");
    s.setValue("frontOnionColor", "300 400 500 600");
  }
  const std::string written = readFile(personalFile(stuff));
  expectPinned(runProbe(stuff, "none"), "colours", "txt");
  EXPECT_EQ(readFile(personalFile(stuff)), written);
  runProbe(stuff, "rewrite");
  expectPinned(readFile(personalFile(stuff)), "colours", "ini");
}

// Preferences through a store in memory, typed (step 15e): what a host
// without QSettings (the iPad) gives it. What it reads (with the renamed
// key, an int for a double and for a bool, a colour of three numbers, a
// value that cannot be read, the level formats, a map with Qt's null
// string) and what it writes, with every item edited, are pinned.
TEST(PreferencesInMemory, AreReadAndWritten) {
  if (platform().empty()) GTEST_SKIP() << "pinned on macOS and Linux only";
  const TFilePath stuff = makeStuff("preferences_memory");
  expectPinned(runProbe(stuff, "memory-edit"), "memory", "txt");
  expectPinned(readFile(stuff.getParentDir() + "dump_store.txt"),
               "memory_store", "txt");
  // nothing on disk
  EXPECT_FALSE(TFileStatus(personalFile(stuff)).doesExist());
}

INSTANTIATE_TEST_SUITE_P(Stores, PreferencesIni, ::testing::Bool(),
                         [](const ::testing::TestParamInfo<bool> &info) {
                           return info.param ? "WithoutQt" : "WithQt";
                         });
