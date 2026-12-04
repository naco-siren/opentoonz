// What the handles, PaletteController and the undo manager tell the
// interface, and when (step 16a of doc/nexttoonz_core_noqt.md): the pinned
// behaviour step 16 must keep while their signals become callbacks behind
// Qt classes of the same names (decision Q16-A (b)).
//
// Every signal is connected (member-function pointers: the Qt classes keep
// them) to a recorder that, when the signal arrives, reads the state of the
// handle and writes a line: the signal, its arguments, and the state read
// at that moment. So the log pins the order of the signals and where each
// falls relative to the change of the state, which is what moving the state
// into a core class and the signals into an observer could change
// unnoticed. The logs are compared with data/handles/<case>.txt;
// NEXTTOONZ_HANDLES_WRITE=1 writes them instead (only to pin them again).
//
// The undo part pins the manager's signals with the history read at each,
// and the history texts the history panel shows, for undos of tnzcore
// (TUndoBlock, the default) and toonzlib (palette, stage objects, the
// palette handle's autopaint toggle), with their arguments.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "tfx.h"
#include "tpalette.h"
#include "tsystem.h"
#include "tundo.h"
#include "toonz/onionskinmask.h"
#include "toonz/palettecmd.h"
#include "toonz/palettecontroller.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/tframehandle.h"
#include "toonz/tfxhandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/tonionskinmaskhandle.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/tstageobjectcmd.h"
#include "toonz/tstageobjectid.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandle.h"
#include "toonz/txshlevelhandle.h"
#include "toonz/txshsimplelevel.h"

#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QString>
#include <QWidget>

#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

// --- the log ---------------------------------------------------------------

class Log {
  std::map<const void *, std::string> m_names;

public:
  std::vector<std::string> lines;

  void name(const void *p, const std::string &n) { m_names[p] = n; }
  std::string of(const void *p) const {
    if (!p) return "null";
    auto it = m_names.find(p);
    return it == m_names.end() ? "?" : it->second;
  }
  void add(const std::string &line) { lines.push_back(line); }
  void step(const std::string &what) { lines.push_back("> " + what); }
  std::string text() const {
    std::string out;
    for (const std::string &l : lines) out += l + "\n";
    return out;
  }
};

std::string b(bool v) { return v ? "true" : "false"; }

TFilePath dataDir() {
  return TFilePath(QString::fromUtf8(NEXTTOONZ_TOONZLIB_DATA_DIR).toStdWString()) +
         "handles";
}

std::string readFile(const TFilePath &path) {
  std::ifstream in(::to_string(path.getWideString()), std::ios::binary);
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

void expectPinned(const Log &log, const std::string &name) {
  const TFilePath pinned = dataDir() + (name + ".txt");
  if (std::getenv("NEXTTOONZ_HANDLES_WRITE")) {
    if (!TFileStatus(dataDir()).doesExist()) TSystem::mkDir(dataDir());
    std::ofstream(::to_string(pinned.getWideString()), std::ios::binary)
        << log.text();
    return;
  }
  ASSERT_TRUE(TFileStatus(pinned).doesExist())
      << ::to_string(pinned.getWideString());
  EXPECT_EQ(log.text(), readFile(pinned)) << name;
}

// --- the state of each handle, as a recorder reads it -----------------------

std::string state(const Log &log, TXsheetHandle *h) {
  return "{xsheet " + log.of(h->getXsheet()) + ", zoom " +
         std::to_string(h->getZoomFactor()) + "}";
}
std::string state(const Log &log, TColumnHandle *h) {
  return "{index " + std::to_string(h->getColumnIndex()) + ", column " +
         log.of(h->getColumn()) + "}";
}
std::string state(const Log &log, TXshLevelHandle *h) {
  return "{level " + log.of(h->getLevel()) + "}";
}
std::string state(const Log &, TOnionSkinMaskHandle *h) {
  const OnionSkinMask &m = h->getOnionSkinMask();
  return "{mos " + std::to_string(m.getMosCount()) + ", fos " +
         std::to_string(m.getFosCount()) + "}";
}
std::string state(const Log &log, TFxHandle *h) {
  return "{fx " + log.of(h->getFx()) + ", previous action \"" +
         h->getPreviousActionString().toStdString() + "\"}";
}
std::string state(const Log &, TObjectHandle *h) {
  return "{object " + h->getObjectId().toString() + ", spline " +
         b(h->isSpline()) + "}";
}
std::string state(const Log &log, TSceneHandle *h) {
  return "{scene " + log.of(h->getScene()) + ", dirty " +
         b(h->getDirtyFlag()) + "}";
}
std::string state(const Log &log, TPaletteHandle *h) {
  TPalette *p = h->getPalette();
  return "{palette " + log.of(p) + ", style " +
         std::to_string(h->getStyleIndex()) + ", param " +
         std::to_string(h->getStyleParamIndex()) +
         (p ? ", palette dirty " + b(p->getDirtyFlag()) : std::string()) + "}";
}
std::string state(const Log &, TFrameHandle *h) {
  return std::string("{") +
         (h->getFrameType() == TFrameHandle::SceneFrame ? "scene" : "level") +
         " frame " + std::to_string(h->getFrame()) + ", fid " +
         h->getFid().expand() + ", playing " + b(h->isPlaying()) +
         ", scrubbing " + b(h->isScrubbing()) + "}";
}

// Connects a signal of handle `h` (named `name` in the log) to the
// recorder; recordArgs also writes the arguments, turned into text by
// `args`.
template <class H>
void record(Log &log, const std::string &name, H *h, void (H::*signal)()) {
  QObject::connect(h, signal,
                   [&log, name, h]() { log.add(name + " " + state(log, h)); });
}

template <class H, class... A, class F>
void recordArgs(Log &log, const std::string &name, H *h,
                void (H::*signal)(A...), F args) {
  QObject::connect(h, signal, [&log, name, h, args](A... a) {
    log.add(name + "(" + args(a...) + ") " + state(log, h));
  });
}

// --- the handles -------------------------------------------------------------

void recordAll(Log &log, const std::string &n, TXsheetHandle *h) {
  record(log, n + ".xsheetSwitched", h, &TXsheetHandle::xsheetSwitched);
  record(log, n + ".xsheetChanged", h, &TXsheetHandle::xsheetChanged);
  record(log, n + ".xsheetSoundChanged", h, &TXsheetHandle::xsheetSoundChanged);
  recordArgs(log, n + ".xsheetCameraChange", h,
                             &TXsheetHandle::xsheetCameraChange,
                             [](int i) { return std::to_string(i); });
  record(log, n + ".zoomScaleChanged", h, &TXsheetHandle::zoomScaleChanged);
}

void recordAll(Log &log, const std::string &n, TPaletteHandle *h) {
  auto boolArg = [](bool v) { return b(v); };
  record(log, n + ".paletteSwitched", h, &TPaletteHandle::paletteSwitched);
  record(log, n + ".paletteChanged", h, &TPaletteHandle::paletteChanged);
  record(log, n + ".paletteTitleChanged", h,
         &TPaletteHandle::paletteTitleChanged);
  record(log, n + ".colorStyleSwitched", h, &TPaletteHandle::colorStyleSwitched);
  recordArgs(log, n + ".colorStyleChanged", h,
                               &TPaletteHandle::colorStyleChanged, boolArg);
  record(log, n + ".colorStyleChangedOnMouseRelease", h,
         &TPaletteHandle::colorStyleChangedOnMouseRelease);
  record(log, n + ".paletteDirtyFlagChanged", h,
         &TPaletteHandle::paletteDirtyFlagChanged);
  record(log, n + ".paletteLockChanged", h, &TPaletteHandle::paletteLockChanged);
}

TEST(HandleSignals, Xsheet) {
  Log log;
  TXsheetHandle h;
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TXsheet *a = scene->getXsheet();
  TXsheetP bx = new TXsheet();
  log.name(a, "A");
  log.name(bx.getPointer(), "B");
  recordAll(log, "xsh", &h);

  log.step("setXsheet(A)");
  h.setXsheet(a);
  log.step("setXsheet(A) again");
  h.setXsheet(a);
  log.step("setXsheet(B)");
  h.setXsheet(bx.getPointer());
  log.step("setXsheet(null)");
  h.setXsheet(nullptr);
  log.step("setXsheet(A)");
  h.setXsheet(a);
  log.step("notifyXsheetChanged");
  h.notifyXsheetChanged();
  log.step("notifyXsheetSwitched");
  h.notifyXsheetSwitched();
  log.step("notifyXsheetSoundChanged");
  h.notifyXsheetSoundChanged();
  log.step("changeXsheetCamera(3)");
  h.changeXsheetCamera(3);
  log.step("notifyZoomScaleChanged(150)");
  h.notifyZoomScaleChanged(150);
  expectPinned(log, "xsheet");
}

TEST(HandleSignals, Column) {
  Log log;
  TColumnHandle h;
  record(log, "column.columnIndexSwitched", &h,
         &TColumnHandle::columnIndexSwitched);
  log.step("setColumnIndex(2)");
  h.setColumnIndex(2);
  log.step("setColumnIndex(2) again");
  h.setColumnIndex(2);
  log.step("setColumn(null)");
  h.setColumn(nullptr);
  log.step("setColumnIndex(-1)");
  h.setColumnIndex(-1);
  log.step("notifyColumnIndexSwitched");
  h.notifyColumnIndexSwitched();
  expectPinned(log, "column");
}

TEST(HandleSignals, Level) {
  Log log;
  TXshLevelHandle h;
  TXshLevelP l1 = new TXshSimpleLevel(L"L1");
  TXshLevelP l2 = new TXshSimpleLevel(L"L2");
  log.name(l1.getPointer(), "L1");
  log.name(l2.getPointer(), "L2");
  recordArgs(
      log, "level.xshLevelSwitched", &h, &TXshLevelHandle::xshLevelSwitched,
      [&log](TXshLevel *old) { return "old " + log.of(old); });
  record(log, "level.xshLevelChanged", &h, &TXshLevelHandle::xshLevelChanged);
  record(log, "level.xshLevelViewChanged", &h,
         &TXshLevelHandle::xshLevelViewChanged);
  record(log, "level.xshLevelTitleChanged", &h,
         &TXshLevelHandle::xshLevelTitleChanged);
  record(log, "level.xshCanvasSizeChanged", &h,
         &TXshLevelHandle::xshCanvasSizeChanged);

  log.step("setLevel(L1)");
  h.setLevel(l1.getPointer());
  log.step("setLevel(L1) again");
  h.setLevel(l1.getPointer());
  log.step("setLevel(L2) (L1 held elsewhere)");
  h.setLevel(l2.getPointer());
  log.step("setLevel(null)");
  h.setLevel(nullptr);
  log.step("notify the four changes");
  h.notifyLevelChange();
  h.notifyLevelViewChange();
  h.notifyLevelTitleChange();
  h.notifyCanvasSizeChange();
  expectPinned(log, "level");
}

TEST(HandleSignals, OnionSkinMask) {
  Log log;
  TOnionSkinMaskHandle h;
  record(log, "onion.onionSkinMaskChanged", &h,
         &TOnionSkinMaskHandle::onionSkinMaskChanged);
  record(log, "onion.onionSkinMaskSwitched", &h,
         &TOnionSkinMaskHandle::onionSkinMaskSwitched);
  OnionSkinMask mask;
  mask.setMos(3, true);
  mask.setFos(5, true);
  log.step("setOnionSkinMask(mos 3, fos 5)");
  h.setOnionSkinMask(mask);
  log.step("notifyOnionSkinMaskChanged");
  h.notifyOnionSkinMaskChanged();
  log.step("clear");
  h.clear();
  log.step("notifyOnionSkinMaskChanged");
  h.notifyOnionSkinMaskChanged();
  expectPinned(log, "onionskin");
}

TEST(HandleSignals, Fx) {
  Log log;
  TFxHandle h;
  TFxP f1 = TFx::create("STD_blurFx");
  TFxP f2 = TFx::create("STD_blurFx");
  ASSERT_TRUE(f1 && f2);
  log.name(f1.getPointer(), "F1");
  log.name(f2.getPointer(), "F2");
  record(log, "fx.fxSwitched", &h, &TFxHandle::fxSwitched);
  record(log, "fx.fxChanged", &h, &TFxHandle::fxChanged);
  record(log, "fx.fxPresetSaved", &h, &TFxHandle::fxPresetSaved);
  record(log, "fx.fxPresetRemoved", &h, &TFxHandle::fxPresetRemoved);
  record(log, "fx.fxSettingsShouldBeSwitched", &h,
         &TFxHandle::fxSettingsShouldBeSwitched);

  log.step("setFx(F1)");
  h.setFx(f1.getPointer());
  log.step("setFx(F1) again");
  h.setFx(f1.getPointer());
  log.step("setFx(F2, no settings switch)");
  h.setFx(f2.getPointer(), false);
  log.step("setPreviousActionString(\"Paste\")");
  h.setPreviousActionString("Paste");
  log.step("notifyFxChanged, PresetSaved, PresetRemoved, onFxNodeDoubleClicked");
  h.notifyFxChanged();
  h.notifyFxPresetSaved();
  h.notifyFxPresetRemoved();
  h.onFxNodeDoubleClicked();
  log.step("setFx(null)");
  h.setFx(nullptr);
  expectPinned(log, "fx");
}

TEST(HandleSignals, Object) {
  Log log;
  TObjectHandle h;
  record(log, "object.objectSwitched", &h, &TObjectHandle::objectSwitched);
  recordArgs(log, "object.objectChanged", &h,
                              &TObjectHandle::objectChanged,
                              [](bool d) { return b(d); });
  record(log, "object.splineChanged", &h, &TObjectHandle::splineChanged);

  log.step("setObjectId(Col2)");
  h.setObjectId(TStageObjectId::ColumnId(1));
  log.step("setObjectId(Col2) again");
  h.setObjectId(TStageObjectId::ColumnId(1));
  log.step("setIsSpline(true)");
  h.setIsSpline(true);
  log.step("setObjectId(Peg1) (resets the spline)");
  h.setObjectId(TStageObjectId::PegbarId(0));
  log.step("notifyObjectIdChanged(true), (false)");
  h.notifyObjectIdChanged(true);
  h.notifyObjectIdChanged(false);
  log.step("notifyObjectIdSwitched");
  h.notifyObjectIdSwitched();
  log.step("commitSplineChanges (no spline object)");
  h.commitSplineChanges();
  expectPinned(log, "object");
}

TEST(HandleSignals, Scene) {
  Log log;
  ToonzScene *s1 = new ToonzScene();
  // freed after the handle: the handle's delayed deletion of S1 (below)
  // goes with it, as no event loop runs here
  std::unique_ptr<ToonzScene> owner(s1);
  TSceneHandle h;
  log.name(s1, "S1");
  record(log, "scene.sceneSwitched", &h, &TSceneHandle::sceneSwitched);
  record(log, "scene.sceneChanged", &h, &TSceneHandle::sceneChanged);
  record(log, "scene.castChanged", &h, &TSceneHandle::castChanged);
  recordArgs(
      log, "scene.castFolderAdded", &h, &TSceneHandle::castFolderAdded,
      [](const TFilePath &p) { return ::to_string(p.getWideString()); });
  record(log, "scene.nameSceneChanged", &h, &TSceneHandle::nameSceneChanged);
  recordArgs(
      log, "scene.preferenceChanged", &h, &TSceneHandle::preferenceChanged,
      [](const QString &s) { return s.toStdString(); });
  recordArgs(log, "scene.pixelUnitSelected", &h,
                             &TSceneHandle::pixelUnitSelected,
                             [](bool on) { return b(on); });
  auto intArg = [](int i) { return std::to_string(i); };
  recordArgs(log, "scene.importPolicyChanged", &h,
                            &TSceneHandle::importPolicyChanged, intArg);
  recordArgs(log, "scene.renamePolicyChanged", &h,
                            &TSceneHandle::renamePolicyChanged, intArg);
  recordArgs(log, "scene.convertPolicyChanged", &h,
                            &TSceneHandle::convertPolicyChanged, intArg);

  log.step("setScene(S1)");
  h.setScene(s1);
  log.step("setScene(S1) again");
  h.setScene(s1);
  log.step("notifySceneChanged()");
  h.notifySceneChanged();
  log.step("notifySceneChanged() again (already dirty)");
  h.notifySceneChanged();
  log.step("notifySceneChanged(false)");
  h.notifySceneChanged(false);
  log.step("notifySceneSwitched");
  h.notifySceneSwitched();
  log.step("setDirtyFlag() (the slot)");
  h.setDirtyFlag();
  log.step("setDirtyFlag(true), setDirtyFlag(false)");
  h.setDirtyFlag(true);
  h.setDirtyFlag(false);
  log.step("notifyCastChange, CastFolderAdded, NameSceneChange");
  h.notifyCastChange();
  h.notifyCastFolderAdded(TFilePath("folder/sub"));
  h.notifyNameSceneChange();
  log.step("notifyPreferenceChanged, PixelUnitSelected, the three policies");
  h.notifyPreferenceChanged("XsheetToolbar");
  h.notifyPixelUnitSelected(true);
  h.notifyImportPolicyChanged(1);
  h.notifyRenamePolicyChanged(2);
  h.notifyConvertPolicyChanged(3);
  log.step("setScene(null) (S1 is deleted later)");
  h.setScene(nullptr);
  expectPinned(log, "scene");
  QObject::disconnect(&h, nullptr, nullptr, nullptr);
}

// The scene a handle switches away from is deleted later (3 seconds, on
// the event loop), not at once.
TEST(HandleSignals, TheOldSceneIsDeletedLater) {
  // The test environment posted work that needs a GUI application (the
  // shader fx's context); this process has none: drop it before the event
  // loop runs.
  QCoreApplication::removePostedEvents(nullptr);
  TSceneHandle h;
  ToonzScene *s1 = new ToonzScene();
  TXsheetP xsh   = s1->getXsheet();  // a reference the scene's deletion drops
  const int held = xsh->getRefCount();
  h.setScene(s1);
  h.setScene(nullptr);
  QCoreApplication::processEvents();
  EXPECT_EQ(xsh->getRefCount(), held) << "deleted at once";
  QElapsedTimer clock;
  clock.start();
  while (xsh->getRefCount() == held && clock.elapsed() < 6000)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  EXPECT_LT(xsh->getRefCount(), held) << "not deleted";
  EXPECT_GE(clock.elapsed(), 2500);
}

TEST(HandleSignals, Palette) {
  Log log;
  TPaletteHandle h;
  TPaletteP p1 = new TPalette();
  TPaletteP p2 = new TPalette();
  p1->addStyle(TPixel32::Red);
  p1->getPage(0)->addStyle(2);
  log.name(p1.getPointer(), "P1");
  log.name(p2.getPointer(), "P2");
  recordAll(log, "palette", &h);

  log.step("setPalette(P1)");
  h.setPalette(p1.getPointer());
  log.step("setPalette(P1, 2) (the same palette)");
  h.setPalette(p1.getPointer(), 2);
  log.step("setStyleIndex(2) again");
  h.setStyleIndex(2);
  log.step("setStyleIndex(2, forced)");
  h.setStyleIndex(2, true);
  log.step("setStyleParamIndex(1)");
  h.setStyleParamIndex(1);
  log.step("notifyPaletteChanged, TitleChanged, ColorStyleSwitched");
  h.notifyPaletteChanged();
  h.notifyPaletteTitleChanged();
  h.notifyColorStyleSwitched();
  log.step("notifyColorStyleChanged() (dragging, sets the dirty flag)");
  h.notifyColorStyleChanged();
  log.step("notifyColorStyleChanged(false, false)");
  p1->setDirtyFlag(false);
  h.notifyColorStyleChanged(false, false);
  log.step("notifyPaletteDirtyFlagChanged, LockChanged, Switched");
  h.notifyPaletteDirtyFlagChanged();
  h.notifyPaletteLockChanged();
  h.notifyPaletteSwitched();
  log.step("setPalette(P2, 1)");
  h.setPalette(p2.getPointer(), 1);
  log.step("setPalette(null)");
  h.setPalette(nullptr);
  expectPinned(log, "palette");
}

TEST(HandleSignals, PaletteController) {
  Log log;
  PaletteController c;
  TPaletteP p1 = new TPalette();
  TPaletteP p2 = new TPalette();
  p1->addStyle(TPixel32::Red);
  p1->getPage(0)->addStyle(2);
  log.name(p1.getPointer(), "P1");
  log.name(p2.getPointer(), "P2");
  recordAll(log, "level", c.getCurrentLevelPalette());
  recordAll(log, "cleanup", c.getCurrentCleanupPalette());
  recordAll(log, "current", c.getCurrentPalette());
  auto cs = [&log, &c]() {
    return " {current " + state(log, c.getCurrentPalette()) + ", auto apply " +
           b(c.isColorAutoApplyEnabled()) + "}";
  };
  QObject::connect(&c, &PaletteController::colorAutoApplyEnabled,
                   [&](bool on) { log.add("controller.colorAutoApplyEnabled(" + b(on) + ")" + cs()); });
  QObject::connect(&c, &PaletteController::colorSampleChanged,
                   [&](const TPixel32 &p) {
                     log.add("controller.colorSampleChanged(" +
                             std::to_string(p.r) + " " + std::to_string(p.g) +
                             " " + std::to_string(p.b) + " " +
                             std::to_string(p.m) + ")" + cs());
                   });
  QObject::connect(&c, &PaletteController::checkPaletteLock,
                   [&]() { log.add("controller.checkPaletteLock" + cs()); });
  QObject::connect(&c, &PaletteController::colorPassivePicked,
                   [&](const QColor &q) {
                     log.add("controller.colorPassivePicked(" +
                             q.name(QColor::HexArgb).toStdString() + ")" + cs());
                   });
  QObject::connect(&c, &PaletteController::stylePassivePicked,
                   [&](int i, int p, int t) {
                     log.add("controller.stylePassivePicked(" +
                             std::to_string(i) + " " + std::to_string(p) + " " +
                             std::to_string(t) + ")" + cs());
                   });

  log.step("level palette: setPalette(P1)");
  c.getCurrentLevelPalette()->setPalette(p1.getPointer());
  log.step("level palette: setStyleIndex(2) (broadcast to the current one)");
  c.getCurrentLevelPalette()->setStyleIndex(2);
  log.step("current palette: notifyColorStyleChanged(false) (broadcast back)");
  c.getCurrentPalette()->notifyColorStyleChanged(false);
  log.step("level palette: notifyPaletteLockChanged");
  c.getCurrentLevelPalette()->notifyPaletteLockChanged();
  log.step("cleanup palette: setPalette(P2)");
  c.getCurrentCleanupPalette()->setPalette(p2.getPointer());
  log.step("cleanup palette: notifyPaletteTitleChanged");
  c.getCurrentCleanupPalette()->notifyPaletteTitleChanged();
  log.step("level palette: notifyPaletteChanged (no longer the current one)");
  c.getCurrentLevelPalette()->notifyPaletteChanged();
  log.step("editLevelPalette");
  c.editLevelPalette();
  log.step("assignCleanupPalette(P1)");
  c.assignCleanupPalette(p1.getPointer());
  log.step("setCurrentPalette(null)");
  c.setCurrentPalette(nullptr);
  log.step("enableColorAutoApply(!on), back");
  const bool on = c.isColorAutoApplyEnabled();
  c.enableColorAutoApply(!on);
  c.enableColorAutoApply(on);
  log.step("setColorSample(1 2 3 4) twice");
  c.setColorSample(TPixel32(1, 2, 3, 4));
  c.setColorSample(TPixel32(1, 2, 3, 4));
  log.step("notifyColorPassivePicked, notifyStylePassivePicked");
  c.notifyColorPassivePicked(QColor(10, 20, 30, 40));
  c.notifyStylePassivePicked(1, 2, 3);
  expectPinned(log, "palettecontroller");
}

TEST(HandleSignals, Frame) {
  Log log;
  TFrameHandle h;
  record(log, "frame.frameSwitched", &h, &TFrameHandle::frameSwitched);
  record(log, "frame.scrubStarted", &h, &TFrameHandle::scrubStarted);
  record(log, "frame.scrubStopped", &h, &TFrameHandle::scrubStopped);
  record(log, "frame.frameTypeChanged", &h, &TFrameHandle::frameTypeChanged);
  record(log, "frame.isPlayingStatusChanged", &h,
         &TFrameHandle::isPlayingStatusChanged);
  QWidget *panel = reinterpret_cast<QWidget *>(0x10);
  log.name(panel, "panel");
  recordArgs(
      log, "frame.triggerNextKeyframe", &h, &TFrameHandle::triggerNextKeyframe,
      [&log](QWidget *w) { return log.of(w); });
  recordArgs(
      log, "frame.triggerPrevKeyframe", &h, &TFrameHandle::triggerPrevKeyframe,
      [&log](QWidget *w) { return log.of(w); });

  log.step("setFrame(3)");
  h.setFrame(3);
  log.step("setFrame(3) again");
  h.setFrame(3);
  log.step("setFid(5) (to a level frame)");
  h.setFid(TFrameId(5));
  log.step("setFrameIds(1 3 5 7), nextFrame, prevFrame, prevFrame");
  h.setFrameIds({TFrameId(1), TFrameId(3), TFrameId(5), TFrameId(7)});
  h.nextFrame();
  h.prevFrame();
  h.prevFrame();
  log.step("firstFrame, lastFrame, setCurrentFrame(2), setFrameIndex(0)");
  h.firstFrame();
  h.lastFrame();
  h.setCurrentFrame(2);
  h.setFrameIndex(0);
  log.step("setFrameIndexByName(\"4\")");
  h.setFrameIndexByName("4");
  log.step("setFrame(0) (back to a scene frame)");
  h.setFrame(0);
  log.step("setFrameRange(2, 9), lastFrame, firstFrame, nextFrame, prevFrame");
  h.setFrameRange(2, 9);
  h.lastFrame();
  h.firstFrame();
  h.nextFrame();
  h.prevFrame();
  log.step("setCurrentFrame(6), setFrameIndexByName(\"8\")");
  h.setCurrentFrame(6);
  h.setFrameIndexByName("8");
  log.step("setPlaying(true), again, false");
  h.setPlaying(true);
  h.setPlaying(true);
  h.setPlaying(false);
  log.step("scrubXsheet(4, 4) (one frame)");
  h.scrubXsheet(4, 4, nullptr);
  log.step("scrubXsheet(1, 6), stopScrubbing, stopScrubbing");
  h.scrubXsheet(1, 6, nullptr);
  h.stopScrubbing();
  h.stopScrubbing();
  log.step("setPlaying(true), scrubXsheet(1, 6) (not while playing)");
  h.setPlaying(true);
  h.scrubXsheet(1, 6, nullptr);
  h.setPlaying(false);
  log.step("emitTriggerNextKeyframe(panel), emitTriggerPrevKeyframe(panel)");
  h.emitTriggerNextKeyframe(panel);
  h.emitTriggerPrevKeyframe(panel);
  expectPinned(log, "frame");
}

// --- the undo manager --------------------------------------------------------

class NamedUndo final : public TUndo {
  std::wstring m_text;

public:
  explicit NamedUndo(const QString &text) : m_text(text.toStdWString()) {}
  int getSize() const override { return 100; }
  void undo() const override {}
  void redo() const override {}
  std::wstring getHistoryString() override { return m_text; }
};

class SilentUndo final : public TUndo {
public:
  int getSize() const override { return 100; }
  void undo() const override {}
  void redo() const override {}
};

std::string history(TUndoManager *m) {
  std::string s = "{count " + std::to_string(m->getHistoryCount()) +
                  ", current " + std::to_string(m->getCurrentHistoryIndex()) +
                  "}";
  return s;
}

// (the manager's listeners since step 16b: the same events the signals
// were, TUndoManagerSignals turns them back into signals)
std::vector<int> managerListeners;

void recordManager(Log &log) {
  TUndoManager *m = TUndoManager::manager();
  managerListeners.push_back(m->addListener([&log, m](TUndoManager::Event e) {
    log.add(std::string(e == TUndoManager::Event::HistoryChanged
                            ? "undo.historyChanged "
                            : "undo.somethingChanged ") +
            history(m));
  }));
}

std::string texts(TUndoManager *m) {
  std::string s;
  for (int i = 1; i <= m->getHistoryCount(); ++i) {
    TUndo *u = m->getUndoItem(i);
    s += std::to_string(i) + ": " +
         (u ? QString::fromStdWString(u->getHistoryString()).toStdString()
            : std::string("-")) +
         "\n";
  }
  return s;
}

class UndoManagerSignals : public ::testing::Test {
protected:
  void SetUp() override { TUndoManager::manager()->reset(); }
  void TearDown() override {
    for (int id : managerListeners) TUndoManager::manager()->removeListener(id);
    managerListeners.clear();
    TUndoManager::manager()->reset();
  }
};

}  // namespace

TEST_F(UndoManagerSignals, AsTheHistoryChanges) {
  Log log;
  TUndoManager *m = TUndoManager::manager();
  recordManager(log);
  log.step("add(A)");
  m->add(new NamedUndo("A"));
  log.step("beginBlock, add(B), add(C), endBlock");
  m->beginBlock();
  m->add(new NamedUndo("B"));
  m->add(new NamedUndo("C"));
  m->endBlock();
  log.step("beginBlock, endBlock (empty)");
  m->beginBlock();
  m->endBlock();
  log.step("undo, undo, undo (nothing left)");
  m->undo();
  m->undo();
  m->undo();
  log.step("redo");
  m->redo();
  log.step("add(D) (drops the redo)");
  m->add(new NamedUndo("D"));
  log.step("popUndo(1)");
  m->popUndo(1);
  log.step("skip, add(E)");
  m->skip();
  m->add(new NamedUndo("E"));
  log.step("reset");
  m->reset();
  expectPinned(log, "undomanager");
}

// The texts the history panel shows: tnzcore's block and default.
TEST_F(UndoManagerSignals, HistoryTextsOfTnzcore) {
  TUndoManager *m = TUndoManager::manager();
  m->add(new SilentUndo());
  m->beginBlock();
  m->add(new NamedUndo("only one"));
  m->endBlock();
  m->beginBlock();
  m->add(new NamedUndo(QString::fromUtf8("first")));
  m->add(new NamedUndo(QString::fromUtf8("last, 日本語 %1")));
  m->endBlock();
  m->beginBlock();
  m->add(new SilentUndo());
  m->add(new SilentUndo());
  m->endBlock();
  Log log;
  log.add(texts(m));
  expectPinned(log, "history_tnzcore");
}

// toonzlib's undos, with their arguments: palette commands, stage object
// commands, the palette handle's autopaint toggle.
TEST_F(UndoManagerSignals, HistoryTextsOfToonzlib) {
  TUndoManager *m = TUndoManager::manager();
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TXsheetHandle xsh;
  xsh.setXsheet(scene->getXsheet());
  TObjectHandle obj;
  TPaletteHandle ph;
  TPaletteP p = new TPalette();
  p->setPaletteName(L"Palette 名");
  p->addStyle(TPixel32::Red);
  p->getPage(0)->addStyle(2);
  ph.setPalette(p.getPointer(), 2);

  PaletteCmd::addPage(&ph, L"新しいページ");
  PaletteCmd::renamePalettePage(&ph, 0, L"renamed, 100%");
  PaletteCmd::createStyle(&ph, p->getPage(0));
  ph.setStyleIndex(2);
  PaletteCmd::renamePaletteStyle(&ph, L"style 名");
  ph.toggleAutopaint();
  TStageObjectCmd::rename(TStageObjectId::ColumnId(0), "column, one", &xsh);
  TStageObjectCmd::addNewPegbar(&xsh, &obj);
  TStageObjectCmd::rename(TStageObjectId::PegbarId(0), "peg %1", &xsh);
  Log log;
  log.add(texts(m));
  expectPinned(log, "history_toonzlib");
}

// Every handle the program makes is a Qt one (toonzqt/qthandle.h): the
// palette handles PaletteController makes through its core's factory too.
TEST(HandleSignals, ThePaletteControllersHandlesAreQtOnes) {
  PaletteController c;
  PaletteControllerCore &core = c;
  EXPECT_NE(dynamic_cast<TPaletteHandle *>(core.getCurrentLevelPalette()),
            nullptr);
  EXPECT_NE(dynamic_cast<TPaletteHandle *>(core.getCurrentCleanupPalette()),
            nullptr);
  EXPECT_NE(dynamic_cast<TPaletteHandle *>(core.getCurrentPalette()), nullptr);
  EXPECT_EQ(c.getCurrentLevelPalette(),
            static_cast<TPaletteHandle *>(core.getCurrentLevelPalette()));
}
