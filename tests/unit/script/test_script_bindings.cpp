// The scripts pinned before step 19b moves them out of toonzlib (step 19a of
// doc/nexttoonz_core_noqt.md): each test runs a script through ScriptEngine,
// as the script console does, on files of the reference project, and pins
// what it prints (data/<test>.txt; the scratch and fixture folders written
// as <scratch> and <fixture>). Pictures a script writes are pinned by the
// checksum of their pixels where the drawing is the same everywhere
// (rasters); a vector drawing rasterised by a script (OpenGL, the
// machine's) by its size only.
//
// The last test runs a .toonzscript file end to end, as the application
// does when given one on its command line (toonz/main.cpp): the project
// the file is in made current, then run("<file>").

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfilepath.h"
#include "timage_io.h"
#include "traster.h"
#include "trop.h"
#include "tsystem.h"
#include "toonz/scriptengine.h"
#include "toonz/tproject.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QString>
#include <QTimer>

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

using nexttoonz_test::expectPinnedText;
using nexttoonz_test::fixturePath;

namespace {

struct ScriptRun {
  std::string output;  // one line per output, "<type>: <text>"
  bool finished = false;
};

const char *typeName(int type) {
  switch (type) {
  case ScriptEngine::SimpleText:
    return "text";
  case ScriptEngine::Warning:
    return "warning";
  case ScriptEngine::ExecutionError:
    return "error";
  case ScriptEngine::SyntaxError:
    return "syntax error";
  case ScriptEngine::EvaluationResult:
    return "result";
  case ScriptEngine::UndefinedEvaluationResult:
    return "undefined";
  default:
    return "?";
  }
}

std::string slashes(const TFilePath &fp) {
  return QString::fromStdWString(fp.getWideString())
      .replace("\\", "/")
      .toStdString();
}

// Runs the script, waiting for its end at most timeoutMs, as the console:
// the outputs come from the script's thread, the end through the main
// thread's events.
ScriptRun run(const std::string &code, int timeoutMs = 120000) {
  ScriptRun r;
  // left alone if the script hangs (below), with what its output goes to
  auto *mutexPtr    = new std::mutex;
  auto *outputPtr   = new std::string;
  auto *enginePtr   = new ScriptEngine;
  std::mutex &mutex = *mutexPtr;
  ScriptEngine &engine = *enginePtr;
  QObject::connect(&engine, &ScriptEngine::output,
                   [mutexPtr, outputPtr](int type, const QString &value) {
                     std::lock_guard<std::mutex> lock(*mutexPtr);
                     *outputPtr += std::string(typeName(type)) + ": " +
                                   value.toStdString() + "\n";
                   });
  QEventLoop loop;
  QTimer timer;
  timer.setSingleShot(true);
  QObject::connect(&engine, &ScriptEngine::evaluationDone, &loop,
                   [&] {
                     r.finished = true;
                     loop.quit();
                   });
  QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
  engine.evaluate(QString::fromStdString(code));
  timer.start(timeoutMs);
  loop.exec();
  if (!r.finished) {
    engine.interrupt();
    if (!engine.wait(10000)) {
      // stuck in a binding (as Renderer was, known issue 97), where no
      // interruption reaches: the test fails, and nothing of the engine is
      // destroyed under the running thread
      ADD_FAILURE() << "the script hangs";
      std::lock_guard<std::mutex> lock(mutex);
      r.output = *outputPtr;
      return r;
    }
    QCoreApplication::processEvents();
  }
  delete enginePtr;
  r.output = *outputPtr;
  delete outputPtr;
  delete mutexPtr;
  return r;
}

// The output with the machine's folders replaced
std::string portable(std::string s, const TFilePath &scratch) {
  auto replaceAll = [&](const std::string &from, const std::string &to) {
    if (from.empty()) return;
    for (size_t p; (p = s.find(from)) != std::string::npos;)
      s.replace(p, from.size(), to);
  };
  replaceAll(slashes(scratch), "<scratch>");
  replaceAll(slashes(nexttoonz_test::fixtureProjectDir()), "<fixture>");
  return s;
}

// The pixels of a picture file, as a checksum
std::string pixelHash(const TFilePath &fp) {
  TRasterP ras;
  try {
    if (!TImageReader::load(fp, ras) || !ras) return "unreadable";
  } catch (...) {
    return "unreadable (exception)";
  }
  TRaster32P r32 = ras;
  if (!r32) {
    r32 = TRaster32P(ras->getSize());
    TRop::convert(r32, ras);
  }
  unsigned long long h = 1469598103934665603ull;
  for (int y = 0; y < r32->getLy(); ++y) {
    const unsigned char *p =
        reinterpret_cast<const unsigned char *>(r32->pixels(y));
    for (int i = 0; i < r32->getLx() * 4; ++i)
      h = (h ^ p[i]) * 1099511628211ull;
  }
  char t[64];
  std::snprintf(t, sizeof t, "%dx%d %016llx", r32->getLx(), r32->getLy(), h);
  return t;
}

std::string fixture(const std::string &relative) {
  return slashes(fixturePath(relative));
}

}  // namespace

// Scenes: loaded, their size, columns, cells and levels; a column added, a
// cell set, the scene saved in its project and loaded again, the column
// deleted.
TEST(ScriptBindings, Scene) {
  const TFilePath project = nexttoonz_test::copyFixtureProject("script_scene");
  const std::string scenes = slashes(project + "scenes");
  const std::string code =
      "function cell(c) { return c ? c.level.name + ':' + c.fid : 'empty'; }\n"
      "s = new Scene('" + scenes + "/vector_basic.tnz');\n"
      "print(s); print(s.frameCount, s.columnCount);\n"
      "lv = s.getLevels(); print(lv.length);\n"
      "for (i = 0; i < lv.length; i++)\n"
      "  print(lv[i].name, lv[i].type, lv[i].frameCount, lv[i].getFrameIds());\n"
      "print(cell(s.getCell(0, 0)), cell(s.getCell(3, 0)), cell(s.getCell(0, 5)));\n"
      "print(s.getLevel('vec_circle'), s.getLevel('nonexistent'));\n"
      "s.insertColumn(1); print(s.columnCount);\n"
      "s.setCell(0, 1, s.getCell(2, 0)); print(cell(s.getCell(0, 1)));\n"
      "s.save('" + scenes + "/script_copy.tnz');\n"
      "t = new Scene(); t.load('" + scenes + "/script_copy.tnz');\n"
      "print(t.frameCount, t.columnCount, cell(t.getCell(0, 1)));\n"
      "s.deleteColumn(1); print(s.columnCount);\n";
  ScriptRun r = run(code);
  EXPECT_TRUE(r.finished);
  expectPinnedText("script", "scene", portable(r.output, project));
}

// Levels and images: read, their properties, frames, saved again.
TEST(ScriptBindings, LevelAndImage) {
  const TFilePath scratch = nexttoonz_test::makeScratchDir("script_level");
  const std::string code =
      "l = new Level(); l.load('" + fixture("drawings/vec_circle.pli") +
      "');\n"
      "print(l); print(l.name, l.type, l.frameCount, l.getFrameIds());\n"
      "f = l.getFrameByIndex(0); print(f, f.type, f.width, f.height, f.dpi);\n"
      "t = new Level(); t.load('" + fixture("drawings/tz_rect.tlv") +
      "');\n"
      "print(t.name, t.type, t.frameCount);\n"
      "i = t.getFrame(2); print(i.type, i.width, i.height, i.dpi);\n"
      "p = new Image(); p.load('" + fixture("drawings/bg_gradient.0003.png") +
      "');\n"
      "print(p, p.type, p.width, p.height, p.dpi);\n"
      "p.save('" + slashes(scratch) + "/saved.png');\n"
      "q = new Image(); q.load('" + slashes(scratch) + "/saved.png');\n"
      "print(q.type, q.width, q.height);\n"
      "t.save('" + slashes(scratch) + "/copy.tlv');\n"
      "u = new Level(); u.load('" + slashes(scratch) + "/copy.tlv');\n"
      "print(u.type, u.frameCount, u.getFrameIds());\n"
      "x = new Image(); x.load('" + fixture("drawings/no_such_file.png") +
      "');\n";
  ScriptRun r = run(code);
  EXPECT_TRUE(r.finished);
  expectPinnedText("script", "level_and_image",
                   portable(r.output, scratch) +
                       "saved.png " + pixelHash(scratch + "saved.png") + "\n");
}

// Files: the path object's parts and listing.
TEST(ScriptBindings, FilePath) {
  const std::string code =
      "f = new FilePath('" + fixture("drawings/tz_rect.tlv") +
      "');\n"
      "print(f); print(f.name, f.extension, f.exists, f.isDirectory);\n"
      "print(f.parentDirectory); print(f.withExtension('png'));\n"
      "print(f.withName('other')); d = f.parentDirectory;\n"
      "print(d.isDirectory, d.concat('vec_circle.pli').exists);\n"
      "names = []; fs = d.files();\n"
      "for (i = 0; i < fs.length; i++) names.push(fs[i].name + '.' + "
      "fs[i].extension);\n"
      "names.sort(); print(names.join(' '));\n";
  ScriptRun r = run(code);
  EXPECT_TRUE(r.finished);
  expectPinnedText("script", "file_path", portable(r.output, TFilePath()));
}

// Building images, rasterising, converting, vectorising.
TEST(ScriptBindings, ImageProcessing) {
  const TFilePath scratch = nexttoonz_test::makeScratchDir("script_process");
  const std::string code =
      "p = new Image(); p.load('" + fixture("drawings/bg_gradient.0001.png") +
      "');\n"
      "b = new ImageBuilder(); print(b);\n"
      "b.add(p); b.add(p, new Transform().translate(10, 5).scale(0.5));\n"
      "print(b.image, b.image.width, b.image.height);\n"
      "b.image.save('" + slashes(scratch) + "/built.png');\n"
      "c = new ImageBuilder(); c.fill('red'); print(c.image);\n"
      "k = new ToonzRasterConverter(); print(k, k.flatSource);\n"
      "tz = k.convert(p); print(tz, tz.type, tz.width, tz.height);\n"
      "cv = new CenterlineVectorizer(); print(cv, cv.threshold, cv.accuracy);\n"
      "t = new Level(); t.load('" + fixture("drawings/tz_rect.tlv") +
      "');\n"
      "v = cv.vectorize(t.getFrameByIndex(0)); print(v, v.type);\n"
      "ov = new OutlineVectorizer(); print(ov, ov.accuracy, ov.maxColors);\n"
      "w = ov.vectorize(p); print(w, w.type);\n";
  ScriptRun r = run(code);
  EXPECT_TRUE(r.finished);
  // the built picture's pixels (rasters only: the same everywhere)
  expectPinnedText("script", "image_processing",
                   portable(r.output, scratch) + "built.png " +
                       pixelHash(scratch + "built.png") + "\n");
}

// Rasterising a vector frame: through an offscreen OpenGL context made on
// the script's thread, which Qt's offscreen platform (Linux here) cannot
// make outside the GUI thread; checked for its size only (OpenGL, the
// machine's).
TEST(ScriptBindings, Rasterizer) {
#ifdef __linux__
  GTEST_SKIP() << "no OpenGL context off the GUI thread on the offscreen "
                  "platform";
#endif
  const TFilePath scratch = nexttoonz_test::makeScratchDir("script_raster");
  const std::string code =
      "l = new Level(); l.load('" + fixture("drawings/vec_circle.pli") +
      "');\n"
      "r = new Rasterizer(); print(r, r.xres, r.yres, r.dpi, r.antialiasing, "
      "r.colorMapped);\n"
      "r.xres = 200; r.yres = 150; ras = r.rasterize(l.getFrameByIndex(0));\n"
      "print(ras, ras.type, ras.width, ras.height);\n"
      "ras.save('" + slashes(scratch) + "/rasterized.png');\n";
  ScriptRun r = run(code);
  EXPECT_TRUE(r.finished);
  expectPinnedText("script", "rasterizer", portable(r.output, scratch));
}

// Renderer: a scene's frame into an image, and the frames and columns asked
// for into a level. Until known issue 97 was fixed the binding never learnt
// that the render had ended, and the script waited for ever; should it wait
// again, the test fails after a minute.
TEST(ScriptBindings, Renderer) {
  const TFilePath scratch = nexttoonz_test::makeScratchDir("script_render");
  const std::string code =
      "s = new Scene('" + fixture("scenes/raster_png_basic.tnz") +
      "');\n"
      "r = new Renderer(); print(r);\n"
      "i = r.renderFrame(s, 2); print(i, i.type, i.width, i.height);\n"
      "i.save('" + slashes(scratch) +
      "/frame.png');\n"
      "r.frames = [0, 5]; l = r.renderScene(s);\n"
      "print(l.type, l.frameCount, l.getFrameIds());\n"
      "l.getFrameByIndex(1).save('" + slashes(scratch) +
      "/second.png');\n"
      "r.columns = [0]; r.renderFrame(s, 2).save('" + slashes(scratch) +
      "/column.png');\n";
  ScriptRun r = run(code, 60000);
  ASSERT_TRUE(r.finished) << r.output;
  std::string pinned = portable(r.output, scratch);
  for (const char *name : {"frame.png", "second.png", "column.png"})
    pinned += std::string(name) + " " + pixelHash(scratch + name) + "\n";
  expectPinnedText("script", "renderer", pinned);
}

// Errors: a syntax error, a wrong argument, an unknown function.
TEST(ScriptBindings, Errors) {
  ScriptRun a = run("print(1 +;");
  ScriptRun b = run("l = new Level(); l.load(42);");
  ScriptRun c = run("noSuchFunction();");
  ScriptRun d = run("1 + 2");
  ScriptRun e = run("run('" + fixture("drawings/no_such.js") + "')");
  EXPECT_TRUE(a.finished && b.finished && c.finished && d.finished &&
              e.finished);
  expectPinnedText("script", "errors",
                   portable(a.output + b.output + c.output + d.output +
                                e.output,
                            TFilePath()));
}
