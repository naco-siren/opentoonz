// What toonzscene.cpp does with QString (step 18a of
// doc/nexttoonz_core_noqt.md, for 18b, which moves those eight uses to the
// standard library): compared, on the same inputs, with that QString code
// copied here. The removal of the scene number from loaded level names
// (getLevelNameWithoutSceneNumber, counting UTF-16 code units), the version
// and frame count a saved scene carries, and the content history split into
// lines at each "||".

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tcontenthistory.h"
#include "tsystem.h"
#include "toonz/preferences.h"
#include "toonz/preferencesitemids.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include <QFile>
#include <QString>
#include <QStringList>

#include <string>
#include <vector>

namespace {

// toonzscene.cpp before step 18b, with the scene's name given
std::wstring qtWithoutSceneNumber(const std::wstring &orgName,
                                  const std::wstring &sceneNameW) {
  QString orgNameQstr = QString::fromStdWString(orgName);
  if (orgNameQstr.size() <= 6) return orgName;
  QString sceneName = QString::fromStdWString(sceneNameW).left(5);
  if (!orgNameQstr.startsWith(sceneName)) return orgName;
  if (!orgNameQstr.contains("_")) return orgName;
  return orgNameQstr.right(orgNameQstr.size() - orgNameQstr.indexOf("_") - 1)
      .toStdWString();
}

// the history's lines, as the save wrote them before step 18b
std::vector<std::wstring> qtHistoryLines(const QString &data) {
  std::vector<std::wstring> lines;
  int i = 0, j;
  while ((j = data.indexOf("||", i)) >= i) {
    lines.push_back(data.mid(i, j - i + 1).toStdWString());
    i = j + 1;
  }
  lines.push_back(data.mid(i).toStdWString());
  return lines;
}

}  // namespace

TEST(ToonzSceneStrings, LevelNameWithoutSceneNumber) {
  Preferences *prefs = Preferences::instance();
  const bool was = prefs->isRemoveSceneNumberFromLoadedLevelNameEnabled();
  prefs->setValue(removeSceneNumberFromLoadedLevelName, true, false);
  const std::vector<std::wstring> scenes = {
      L"c0001", L"c0001_shot", L"c0001A", L"ab", L"\U0001F600c01_x",
      L"日本語のシーン"};
  const std::vector<std::wstring> names = {
      L"",           L"c0001",          L"c0001_",       L"c0001_hogehoge",
      L"c0001A_0001", L"c0002_hogehoge", L"c0001hogehoge", L"c0001_a_b_c",
      L"ab_cdefgh",  L"\U0001F600c01_xyz", L"\U0001F600c0_xyz",
      L"日本語のシ_level", L"c0001é_été"};
  for (const std::wstring &sceneName : scenes) {
    ToonzScene scene;
    scene.setScenePath(nexttoonz_test::makeScratchDir("scene_strings") +
                       TFilePath(sceneName + L".tnz"));
    ASSERT_EQ(scene.getSceneName(), sceneName);
    for (const std::wstring &name : names)
      EXPECT_EQ(scene.getLevelNameWithoutSceneNumber(name),
                qtWithoutSceneNumber(name, sceneName))
          << QString::fromStdWString(sceneName).toStdString() << " / "
          << QString::fromStdWString(name).toStdString();
  }
  prefs->setValue(removeSceneNumberFromLoadedLevelName, was, false);
}

TEST(ToonzSceneStrings, SavedVersionFrameCountAndHistory) {
  ToonzScene scene;
  scene.getContentHistory(true)->deserializeW(
      L"first line||second ||| third|end||x|| é日 ||");
  const TFilePath fp =
      nexttoonz_test::makeScratchDir("scene_strings_save") + "saved.tnz";
  scene.save(fp);

  QFile f(QString::fromStdWString(fp.getWideString()));
  ASSERT_TRUE(f.open(QIODevice::ReadOnly));
  const QString text = QString::fromUtf8(f.readAll());

  // <tnz version="MAJOR.MINOR" framecount="N">, as QString::number wrote them
  const int tnz = text.indexOf("<tnz ");
  ASSERT_GE(tnz, 0);
  const QString tag = text.mid(tnz, text.indexOf('>', tnz) - tnz);
  EXPECT_TRUE(tag.contains("version=\"" + QString::number(71) + "." +
                           QString::number(1) + "\""))
      << tag.toStdString();
  EXPECT_TRUE(tag.contains(
      "framecount=\"" +
      QString::number(scene.getXsheet()->getFrameCount()) + "\""))
      << tag.toStdString();

  // the history, one line per chunk
  const int from = text.indexOf("<history>"), to = text.indexOf("</history>");
  ASSERT_GE(from, 0);
  ASSERT_GT(to, from);
  QStringList written =
      text.mid(from + 9, to - from - 9).split('\n', Qt::SkipEmptyParts);
  for (QString &l : written) l = l.trimmed();
  written.removeAll(QString());
  const std::vector<std::wstring> expected =
      qtHistoryLines(scene.getContentHistory()->serialize());
  ASSERT_EQ(written.size(), (int)expected.size());
  for (size_t k = 0; k < expected.size(); ++k) {
    // TOStream quotes strings with spaces and the like
    QString w = written[int(k)];
    if (w.startsWith('"') && w.endsWith('"')) w = w.mid(1, w.size() - 2);
    EXPECT_EQ(w.toStdWString(), expected[k]) << k;
  }
}
