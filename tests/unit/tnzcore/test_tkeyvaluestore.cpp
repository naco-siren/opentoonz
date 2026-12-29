// TKeyValueStore's factory (step 6b of doc/nexttoonz_core_noqt.md), in both
// builds: an injected factory is the one open() uses, setFactory hands back
// the one it replaced, and nullptr restores the core's own, which holds
// nothing and writes nothing.

#include <gtest/gtest.h>

#include "tenv.h"
#include "tfilepath_io.h"
#include "tkeyvaluestore.h"
#include "tsystem.h"

#include "memory_key_value_store.h"

#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

using nexttoonz_test::MemoryKeyValueStore;

MemoryKeyValueStore::Values memory;
std::vector<std::wstring> opened;

std::wstring text(const std::string &key) {
  return MemoryKeyValueStore::text(memory, key);
}

std::unique_ptr<TKeyValueStore> openMemory(const TFilePath &path) {
  opened.push_back(path.getWideString());
  return std::unique_ptr<TKeyValueStore>(new MemoryKeyValueStore(memory));
}

}  // namespace

TEST(TKeyValueStore, InjectedFactoryIsTheOneOpenUses) {
  memory.clear();
  opened.clear();
  TKeyValueStore::Factory programs = TKeyValueStore::setFactory(&openMemory);
  ASSERT_NE(programs, nullptr);
  {
    auto store = TKeyValueStore::open(TFilePath("some/settings.ini"));
    EXPECT_FALSE(store->contains("group/key"));
    EXPECT_EQ(store->stringValue("group/key", L"default"), L"default");
    store->setStringValue("group/key", L"café, \"quoted\"");
    store->sync();
  }
  EXPECT_EQ(opened, std::vector<std::wstring>{L"some/settings.ini"});
  EXPECT_EQ(text("group/key"), L"café, \"quoted\"");
  EXPECT_TRUE(TKeyValueStore::open(TFilePath("x.ini"))->contains("group/key"));

  // setFactory hands back what it replaces
  EXPECT_EQ(TKeyValueStore::setFactory(programs), &openMemory);
  EXPECT_EQ(TKeyValueStore::setFactory(programs), programs);
  opened.clear();
  TKeyValueStore::open(TFilePath("y.ini"));
  EXPECT_TRUE(opened.empty());
}

// nullptr is the core's own
TEST(TKeyValueStore, TheStoreWithoutAFactoryHoldsNothing) {
  TKeyValueStore::Factory programs = TKeyValueStore::setFactory(nullptr);
  auto store = TKeyValueStore::open(TFilePath("anything.ini"));
  store->setStringValue("key", L"value");
  store->sync();
  EXPECT_FALSE(store->contains("key"));
  EXPECT_EQ(store->stringValue("key", L"d"), L"d");
  EXPECT_EQ(store->stringValue("key"), L"");
  // the typed values (step 15b): nothing held, the defaults given back
  store->setIntValue("int", 5);
  store->setDoubleValue("double", 2.5);
  store->setSizeValue("size", TDimension(3, 4));
  store->setStringMapValue("map", {{L"a", L"b"}});
  for (const char *key : {"int", "double", "size", "map"}) {
    EXPECT_FALSE(store->contains(key)) << key;
    EXPECT_FALSE(store->canConvert(key, TKeyValueStore::ValueType::Int));
    EXPECT_FALSE(store->canConvert(key, TKeyValueStore::ValueType::Size));
    EXPECT_FALSE(store->containsGroup(key));
  }
  EXPECT_EQ(store->intValue("int", 7), 7);
  EXPECT_EQ(store->boolValue("int", true), true);
  EXPECT_EQ(store->doubleValue("double", 0.5), 0.5);
  EXPECT_EQ(store->sizeValue("size", TDimension(8, 9)), TDimension(8, 9));
  EXPECT_TRUE(store->stringMapValue("map").empty());
  store->remove("int");
  TKeyValueStore::setFactory(programs);
}

// The memory store of the tests holds what is set, typed, and is what an
// injected store looks like from the core (the store of a host without
// Qt; Preferences through it in step 15e).
TEST(TKeyValueStore, AnInjectedStoreHoldsTypedValues) {
  memory.clear();
  TKeyValueStore::Factory previous = TKeyValueStore::setFactory(&openMemory);
  {
    auto store = TKeyValueStore::open(TFilePath("typed.ini"));
    store->setIntValue("levelFormats/size", 2);
    store->setStringValue("levelFormats/1/name", L"one");
    store->setDoubleValue("levelFormats/1/dpi", 72.5);
    store->setSizeValue("iconSize", TDimension(80, 45));
    store->setStringMapValue("lut", {{L"Monitor", L"/a b.cube"}});
    store->setStringValue("flag", L"1");
  }
  auto store = TKeyValueStore::open(TFilePath("typed.ini"));
  using T = TKeyValueStore::ValueType;
  EXPECT_TRUE(store->containsGroup("levelFormats"));
  EXPECT_TRUE(store->containsGroup("levelFormats/1"));
  EXPECT_FALSE(store->containsGroup("iconSize"));
  EXPECT_EQ(store->intValue("levelFormats/size", 0), 2);
  EXPECT_EQ(store->doubleValue("levelFormats/1/dpi", 0), 72.5);
  EXPECT_EQ(store->intValue("missing", -3), -3);
  EXPECT_TRUE(store->canConvert("iconSize", T::Size));
  EXPECT_FALSE(store->canConvert("iconSize", T::Int));
  EXPECT_EQ(store->sizeValue("iconSize", TDimension()), TDimension(80, 45));
  EXPECT_TRUE(store->canConvert("lut", T::StringMap));
  EXPECT_EQ(*store->stringMapValue("lut").at(L"Monitor"), L"/a b.cube");
  EXPECT_TRUE(store->canConvert("flag", T::Bool));
  EXPECT_TRUE(store->boolValue("flag", false));
  store->remove("levelFormats");
  EXPECT_FALSE(store->containsGroup("levelFormats"));
  EXPECT_FALSE(store->contains("levelFormats/size"));
  EXPECT_TRUE(store->contains("iconSize"));
  TKeyValueStore::setFactory(previous);
}

// The settings file without Qt, in the build that has none: written, read and
// written again. That it is QSettings' own file: test_tkeyvaluestore_qt.cpp.
TEST(TKeyValueStore, AFileIsWrittenAndReadWithoutQt) {
  const TFilePath folder = TSystem::getUniqueFileW(L"nt_ini");
  const TFilePath file   = folder + "deeper/settings.ini";
  const auto bytes       = [&file] {
    Tifstream is(file);
    return std::string{std::istreambuf_iterator<char>(is), {}};
  };
  {
    auto store = TKeyValueStore::openIni(file);
    EXPECT_FALSE(store->contains("a"));
    store->sync();  // nothing to write, no file
    EXPECT_FALSE(TFileStatus(file).doesExist());
    store->setStringValue("text", L" caf\u00e9; \U0001F600");
    store->setIntValue("list/size", 2);
    store->setDoubleValue("list/1/dpi", 72.5);
    store->setSizeValue("size", TDimension(3, 4));
    store->setStringMapValue("map", {{L"b", std::nullopt}, {L"a", L"1"}});
  }
  EXPECT_EQ(
      bytes(),
      "[General]\n"
      "map=@Variant(\\0\\0\\0\\b\\0\\0\\0\\x2\\0\\0\\0\\x2\\0\\x62\\0\\0"
      "\\0\\n\\xff\\xff\\xff\\xff\\0\\0\\0\\x2\\0\\x61\\0\\0\\0\\n\\0\\0\\0"
      "\\x2\\0\\x31)\n"
      "size=@Size(3 4)\n"
      "text=\" caf\\xe9; \\xd83d\\xde00\"\n"
      "\n[list]\n1\\dpi=72.5\nsize=2\n");
  {
    auto store = TKeyValueStore::openIni(file);
    EXPECT_EQ(store->stringValue("text"), L" caf\u00e9; \U0001F600");
    EXPECT_EQ(store->intValue("list/size", 0), 2);
    EXPECT_EQ(store->doubleValue("list/1/dpi", 0), 72.5);
    EXPECT_EQ(store->sizeValue("size", TDimension()), TDimension(3, 4));
    const TKeyValueStore::StringMap map = store->stringMapValue("map");
    ASSERT_EQ(map.size(), 2u);
    EXPECT_EQ(map.at(L"a"), std::optional<std::wstring>(L"1"));
    EXPECT_FALSE(map.at(L"b"));
    store->remove("map");
    store->remove("text");
    store->remove("list");
  }
  EXPECT_EQ(bytes(), "[General]\nsize=@Size(3 4)\n");
  TSystem::rmDirTree(folder);
}

// tenv reads the system variables through the store, with Qt or without
// (step 6c moved tenv.cpp into the build without Qt).
TEST(TKeyValueStore, TEnvReadsThroughTheInjectedStore) {
  memory.clear();
  opened.clear();
  TKeyValueStore::Factory previous = TKeyValueStore::setFactory(&openMemory);
  const std::string var = TEnv::getSystemVarPrefix() + "CONFIG";
  memory[var]           = L"/injected/config";
  EXPECT_EQ(TEnv::getSystemVarStringValue(var), "/injected/config");
  ASSERT_FALSE(opened.empty());
  EXPECT_NE(opened.back().find(L"SystemVar.ini"), std::wstring::npos);
  TKeyValueStore::setFactory(previous);
}
