// TLevelWriter::renumberFids() without Qt (step 8d-0 of
// doc/nexttoonz_core_noqt.md) against the Qt version, which the build with Qt
// used until step 20b (Windows still does): the same frame files, renumbered
// the same way, leave the same folders behind. Qt build only.

#include <gtest/gtest.h>

#include "tfilepath.h"
#include "tsystem.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>

#include <map>
#include <random>
#include <vector>

// tlevel_io.cpp
void renumberFidsWithoutQt(const TFilePath &path,
                           const std::map<TFrameId, TFrameId> &table);

namespace {

// The Qt version, as it was in tlevel_io_qt.cpp.
void renumberFidsWithQt(const TFilePath& m_path,
                        const std::map<TFrameId, TFrameId>& table) {
  typedef std::map<TFrameId, TFrameId> Table;

  struct locals {
    static inline QString qstring(const TFilePath& fp) {
      return QString::fromStdWString(fp.getWideString());
    }
    static inline QString temp(const QString& str) {
      return str + QString("_");
    }
  };

  if (m_path.getDots() == "..") {
    try {
      // Extract all image file paths of the level
      QDir parentDir(
          QString::fromStdWString(m_path.getParentDir().getWideString()));
      parentDir.setFilter(QDir::Files);

      QStringList nameFilters;
      // check for both period and underscore
      nameFilters << QString::fromStdWString(m_path.getWideName()) + ".*." +
                         QString::fromStdString(m_path.getType())
                  << QString::fromStdWString(m_path.getWideName()) + "_*." +
                         QString::fromStdString(m_path.getType());
      parentDir.setNameFilters(nameFilters);

      TFilePathSet fpset;
      TSystem::readDirectory(fpset, parentDir, false);  // Could throw

      // Traverse each file, trying to match it with a table entry
      std::vector<QString> storedDstPaths;

      TFilePathSet::iterator st, sEnd(fpset.end());
      for (st = fpset.begin(); st != sEnd; ++st) {
        const QString& src  = locals::qstring(*st);
        const TFrameId& fid = st->getFrame();  // Could throw ! (and I'm quite
                                               // appalled of that  o.o')

        Table::const_iterator dt(table.find(fid));
        if (dt == table.end()) {
          // The frame must be removed
          QFile::remove(src);
        } else {
          if (fid == dt->second) continue;

          // The frame must be renumbered
          const QString& dst = locals::qstring(st->withFrame(dt->second));

          if (!QFile::rename(src, dst)) {
            // Use a temporary file rename to ensure that other frames to be
            // renumbered
            // are not overwritten.
            if (QFile::rename(locals::qstring(*st), locals::temp(dst)))
              storedDstPaths.push_back(dst);

            // If the second rename did not happen, the problem was not on dst,
            // but on src.
            // Alas, it means that rename on source is not possible - skip.
          }
        }
      }

      // At this point, temporaries should be restored to originals. In case the
      // rename of one of those files cannot be finalized, leave the temporary -
      // as
      // it may be impossible to roll back (another frame could have been
      // renumbered
      // to the would-roll-back frame) !

      std::vector<QString>::iterator dt, dEnd(storedDstPaths.end());
      for (dt = storedDstPaths.begin(); dt != dEnd; ++dt)
        QFile::rename(locals::temp(*dt), *dt);
    } catch (...) {
      // Could not read the directory - skip silently
    }
  }
}

void write(const QString &path, const QByteArray &content) {
  QFile f(path);
  ASSERT_TRUE(f.open(QIODevice::WriteOnly)) << path.toStdString();
  f.write(content);
}

// Every entry of the folder, with what a file holds.
QStringList listing(const QString &dir) {
  QStringList out;
  QDir d(dir);
  for (const QFileInfo &fi :
       d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System |
                           QDir::NoDotAndDotDot,
                       QDir::Name)) {
    QString line = fi.fileName();
    if (fi.isSymLink()) line += " -> " + fi.symLinkTarget().section('/', -1);
    if (fi.isDir())
      line += "/";
    else if (fi.exists()) {
      QFile f(fi.filePath());
      f.open(QIODevice::ReadOnly);
      line += " = " + QString::fromUtf8(f.readAll());
    }
    out << line;
  }
  return out;
}

// A level a..png with frames 1 to n, written in a folder with its
// neighbours: the other way of writing a frame number, other levels, other
// cases, hidden files, a folder and links that look like frames.
void makeFolder(const QString &dir, int n, std::mt19937 &rnd) {
  QDir().mkpath(dir);
  for (int i = 1; i <= n; ++i) {
    QString num = QString("%1").arg(i, 4, 10, QChar('0'));
    QString sep = (rnd() % 4 == 0) ? "_" : ".";
    write(dir + "/a" + sep + num + ".png", ("frame " + num).toUtf8());
  }
  write(dir + "/a.0001a.png", "with a letter");
  write(dir + "/A.0002.PNG", "another case");
  write(dir + "/.a.0003.png", "hidden");
  write(dir + "/b.0001.png", "another level");
  write(dir + "/a.0004.png_", "a leftover temporary");
  write(dir + "/a.png", "no frame");
  QDir().mkpath(dir + "/a.0005.png");
  QFile::link(dir + "/a.0001.png", dir + "/a.0099.png");
  QFile::link(dir + "/gone", dir + "/a.0098.png");
}

}  // namespace

TEST(RenumberFids, WithoutQtLeavesWhatQtLeaves) {
  std::mt19937 rnd(9);
  for (int round = 0; round < 60; ++round) {
    SCOPED_TRACE(round);
    QTemporaryDir tmp;
    ASSERT_TRUE(tmp.isValid());
    const int n = 2 + int(rnd() % 8);
    std::mt19937 layout(round);
    makeFolder(tmp.path() + "/qt", n, layout);
    layout.seed(round);
    makeFolder(tmp.path() + "/std", n, layout);

    // a table: frames kept, moved (onto each other, onto frames that
    // exist, onto new ones) and left out (removed)
    std::map<TFrameId, TFrameId> table;
    for (int i = 1; i <= n + 2; ++i) {
      int r = int(rnd() % 5);
      if (r == 0) continue;
      table[TFrameId(i)] = TFrameId(r == 1 ? i : 1 + int(rnd() % (n + 3)));
    }
    if (rnd() % 3 == 0) table[TFrameId(1, L"a")] = TFrameId(7);

    const std::wstring level = L"/a..png";
    renumberFidsWithQt(TFilePath((tmp.path() + "/qt").toStdWString() + level),
                       table);
    renumberFidsWithoutQt(
        TFilePath((tmp.path() + "/std").toStdWString() + level), table);
    // compared as text: QList's operator== uses stdext::make_checked_array_iterator
    // in Qt 5.15.2 under MSVC, which Visual Studio 2026 no longer has
    EXPECT_EQ(listing(tmp.path() + "/std").join('\n'),
              listing(tmp.path() + "/qt").join('\n'));
  }
}

TEST(RenumberFids, AFolderThatIsNotThereIsLeftAlone) {
  std::map<TFrameId, TFrameId> table{{TFrameId(1), TFrameId(2)}};
  renumberFidsWithoutQt(TFilePath(L"/no/such/folder/a..png"), table);
  renumberFidsWithQt(TFilePath(L"/no/such/folder/a..png"), table);
}
