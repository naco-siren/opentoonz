// Scripts that render, and a .toonzscript file run end to end (step 19a of
// doc/nexttoonz_core_noqt.md): see test_script_bindings.cpp.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfilepath.h"
#include "tsystem.h"
#include "toonz/scriptengine.h"
#include "toonz/tproject.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QString>
#include <QTimer>

#include <chrono>
#include <mutex>
#include <string>
#include <thread>

using nexttoonz_test::expectPinnedText;
using nexttoonz_test::fixturePath;

namespace {

std::string slashes(const TFilePath &fp) {
  return QString::fromStdWString(fp.getWideString())
      .replace("\\", "/")
      .toStdString();
}

std::string replaced(std::string s, const std::string &from,
                     const std::string &to) {
  if (from.empty()) return s;
  for (size_t p; (p = s.find(from)) != std::string::npos;)
    s.replace(p, from.size(), to);
  return s;
}

}  // namespace

// Renderer.renderFrame(scene, frame): the scene's fxs rendered into an
// image. Waited for at most a minute: the binding waits for its render port
// to be told the render ended. Disabled: that never comes, the port's
// onRenderFinished() does not override TRenderPort's
// onRenderFinished(bool), so the script waits for ever (since 2016; known
// issue 97).
TEST(ScriptRun, DISABLED_RendererRendersAFrame) {
  const TFilePath scratch = nexttoonz_test::makeScratchDir("script_render");
  std::mutex mutex;
  std::string output;
  bool finished = false;
  ScriptEngine engine;
  QObject::connect(&engine, &ScriptEngine::output,
                   [&](int type, const QString &value) {
                     std::lock_guard<std::mutex> lock(mutex);
                     output += std::to_string(type) + ": " +
                               value.toStdString() + "\n";
                   });
  QEventLoop loop;
  QTimer timer;
  timer.setSingleShot(true);
  QObject::connect(&engine, &ScriptEngine::evaluationDone, &loop, [&] {
    finished = true;
    loop.quit();
  });
  QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
  const std::string code =
      "s = new Scene('" + slashes(fixturePath("scenes/raster_png_basic.tnz")) +
      "');\n"
      "r = new Renderer(); print(r);\n"
      "i = r.renderFrame(s, 2); print(i, i.type, i.width, i.height);\n"
      "i.save('" + slashes(scratch) + "/frame.png');\n";
  engine.evaluate(QString::fromStdString(code));
  timer.start(60000);
  loop.exec();
  if (!finished) {
    engine.interrupt();
    engine.wait(10000);
  }
  std::lock_guard<std::mutex> lock(mutex);
  EXPECT_TRUE(finished) << "the render did not end within a minute:\n"
                        << output;
  expectPinnedText("script", "renderer",
                   replaced(output, slashes(scratch), "<scratch>"));
}

// A .toonzscript file run as the application runs one given on its command
// line (toonz/main.cpp): the project of the file's folder made current
// (scripts/scenes.xml names it), run("<file>"), the main thread waiting for
// the script's end.
TEST(ScriptRun, AToonzscriptFileEndToEnd) {
  const TFilePath project = nexttoonz_test::copyFixtureProject("script_e2e");
  const TFilePath script  = project + "scripts" + "e2e.toonzscript";
  const std::string text =
      "// the reference project's raster scene: its levels, a frame\n"
      "// built over another and written, the scene saved under another\n"
      "// name\n"
      "s = new Scene('" +
      slashes(project + "scenes" + "raster_png_basic.tnz") +
      "');\n"
      "print('frames', s.frameCount);\n"
      "l = s.getLevels()[0]; print(l.name, l.type, l.frameCount);\n"
      "b = new ImageBuilder(); b.add(l.getFrameByIndex(0));\n"
      "b.add(l.getFrameByIndex(4), new Transform().translate(20, 10));\n"
      "img = b.image; print(img.type, img.width, img.height);\n"
      "img.save('" + slashes(project + "outputs" + "e2e.png") + "');\n"
      "s.save('" + slashes(project + "scenes" + "e2e_copy.tnz") + "');\n"
      "print(new FilePath('" + slashes(project + "outputs" + "e2e.png") +
      "').exists, new FilePath('" +
      slashes(project + "scenes" + "e2e_copy.tnz") + "').exists);\n";
  {
    QFile f(script.getQString());
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(text.data(), qint64(text.size()));
  }

  // as toonz/main.cpp
  TProjectManager *pm = TProjectManager::instance();
  auto sceneProject   = pm->loadSceneProject(script);
  ASSERT_TRUE(sceneProject) << "no project for the script";
  const TFilePath oldProjectPath = pm->getCurrentProjectPath();
  if (!sceneProject->isCurrent())
    pm->setCurrentProjectPath(sceneProject->getProjectPath());
  std::mutex mutex;
  std::string output;
  {
    ScriptEngine engine;
    QObject::connect(&engine, &ScriptEngine::output,
                     [&](int type, const QString &value) {
                       std::lock_guard<std::mutex> lock(mutex);
                       output += std::to_string(type) + ": " +
                                 value.toStdString() + "\n";
                     });
    QString s = QString::fromStdWString(script.getWideString())
                    .replace("\\", "\\\\")
                    .replace("\"", "\\\"");
    engine.evaluate(QString("run(\"%1\")").arg(s));
    EXPECT_TRUE(engine.wait(120000)) << "the script did not end";
    QCoreApplication::processEvents();
  }
  pm->setCurrentProjectPath(oldProjectPath);
  std::lock_guard<std::mutex> lock(mutex);
  EXPECT_TRUE(TFileStatus(project + "outputs" + "e2e.png").doesExist());
  EXPECT_TRUE(TFileStatus(project + "scenes" + "e2e_copy.tnz").doesExist());
  expectPinnedText("script", "end_to_end",
                   replaced(output, slashes(project), "<project>"));
}
