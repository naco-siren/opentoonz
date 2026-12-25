// The handles' core classes on their own, without Qt (step 16e of
// doc/nexttoonz_core_noqt.md): their listeners hear what the Qt signals
// told, when they told it, and the rules of tlistenerlist.h hold for
// them, a listener destroying the handle included (Qt's direct
// connections were safe for that within the emission; the sender's code
// after an emit was not). Run in the sanitizer build too, which checks
// that nothing touches a handle after it is gone.

#include <gtest/gtest.h>

#include "tfx.h"
#include "tpalette.h"
#include "toonz/cleanupparameters.h"
#include "toonz/palettecontrollercore.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"

#include <memory>
#include <string>
#include <vector>

namespace {
typedef std::vector<std::string> Calls;
}

// The core alone tells what the signals told, the state already changed.
TEST(HandleListeners, TheCoreTellsAfterTheStateChanged) {
  TSceneHandleCore h;
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  Calls calls;
  h.addListener([&](const TSceneHandleCore::Notification &n) {
    calls.push_back(std::to_string(int(n.event)) + (h.getDirtyFlag() ? " dirty" : " clean") +
                    (h.getScene() ? " scene" : " none"));
  });
  h.setScene(scene.get());
  h.notifySceneChanged();
  const Calls expected = {
      std::to_string(int(TSceneHandleCore::Event::SceneSwitched)) + " clean scene",
      std::to_string(int(TSceneHandleCore::Event::SceneChanged)) + " clean scene",
      std::to_string(int(TSceneHandleCore::Event::NameSceneChanged)) + " dirty scene"};
  EXPECT_EQ(calls, expected);
  h.setScene(nullptr);  // the core disposes of the scene at once
  scene.release();
}

TEST(HandleListeners, ListenersAddedOrRemovedMeanwhile) {
  TColumnHandleCore h;
  Calls calls;
  int b = 0, added = 0;
  h.addListener([&](TColumnHandleCore::Event) {
    calls.push_back("a");
    h.removeListener(b);
    if (!added)
      added = h.addListener([&](TColumnHandleCore::Event) { calls.push_back("new"); });
  });
  b = h.addListener([&](TColumnHandleCore::Event) { calls.push_back("b"); });
  h.setColumnIndex(1);
  h.setColumnIndex(2);
  EXPECT_EQ(calls, (Calls{"a", "a", "new"}));
}

// A listener destroys the handle: no one is told any more, and the handle
// does nothing more (the sanitizers check it touches nothing).
TEST(HandleListeners, AListenerDestroysTheXsheetHandle) {
  auto h = std::make_unique<TXsheetHandleCore>();
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  Calls calls;
  h->addListener([&](TXsheetHandleCore::Event, int) {
    calls.push_back("first");
    h.reset();
  });
  h->addListener([&](TXsheetHandleCore::Event, int) { calls.push_back("second"); });
  TXsheetHandleCore *raw = h.get();
  raw->setXsheet(scene->getXsheet());
  EXPECT_EQ(calls, (Calls{"first"}));
  EXPECT_FALSE(h);
}

TEST(HandleListeners, AListenerDestroysTheSceneHandle) {
  // while the scene changes: the dirty flag is not set afterwards
  {
    auto h = std::make_unique<TSceneHandleCore>();
    Calls calls;
    h->addListener([&](const TSceneHandleCore::Notification &n) {
      calls.push_back(std::to_string(int(n.event)));
      h.reset();
    });
    h->notifySceneChanged();
    EXPECT_EQ(calls, (Calls{std::to_string(int(TSceneHandleCore::Event::SceneChanged))}));
  }
  // while the scene is switched: the old scene is deleted at once
  {
    auto h          = std::make_unique<TSceneHandleCore>();
    ToonzScene *s1  = new ToonzScene();
    TXsheetP xsheet = s1->getXsheet();
    const int held  = xsheet->getRefCount();
    std::unique_ptr<ToonzScene> s2(new ToonzScene());
    h->setScene(s1);
    h->addListener([&](const TSceneHandleCore::Notification &) { h.reset(); });
    h->setScene(s2.get());
    EXPECT_FALSE(h);
    EXPECT_LT(xsheet->getRefCount(), held);  // S1 is gone
  }
}

TEST(HandleListeners, AListenerDestroysTheFxHandle) {
  auto h = std::make_unique<TFxHandleCore>();
  TFxP fx = TFx::create("STD_blurFx");
  ASSERT_TRUE(fx);
  Calls calls;
  h->addListener([&](TFxHandleCore::Event e) {
    calls.push_back(std::to_string(int(e)));
    h.reset();
  });
  h->setFx(fx.getPointer());  // the settings switch is not told
  EXPECT_EQ(calls, (Calls{std::to_string(int(TFxHandleCore::Event::FxSwitched))}));
}

TEST(HandleListeners, AListenerDestroysTheFrameHandle) {
  // between the frame type and the frame
  {
    auto h = std::make_unique<TFrameHandleCore>();
    Calls calls;
    h->addListener([&](TFrameHandleCore::Event e) {
      calls.push_back(std::to_string(int(e)));
      h.reset();
    });
    h->setFid(TFrameId(3));
    EXPECT_EQ(calls,
              (Calls{std::to_string(int(TFrameHandleCore::Event::FrameTypeChanged))}));
  }
  // when scrubbing starts
  {
    auto h = std::make_unique<TFrameHandleCore>();
    h->addListener([&](TFrameHandleCore::Event e) {
      if (e == TFrameHandleCore::Event::ScrubStarted) h.reset();
    });
    h->scrubXsheet(1, 6, nullptr);
    EXPECT_FALSE(h);
  }
  // on the first frame of a scrub
  {
    auto h = std::make_unique<TFrameHandleCore>();
    h->addListener([&](TFrameHandleCore::Event e) {
      if (e == TFrameHandleCore::Event::FrameSwitched) h.reset();
    });
    h->scrubXsheet(1, 6, nullptr);
    EXPECT_FALSE(h);
  }
}

// Palettes broadcast to one another: the current one tells what the level
// one broadcasts; a handle may go while it broadcasts (to itself first).
TEST(HandleListeners, PaletteBroadcasts) {
  TPaletteP palette = new TPalette();
  {
    PaletteControllerCore c;
    c.getCurrentLevelPalette()->setPalette(palette.getPointer());
    Calls calls;
    c.getCurrentLevelPalette()->addListener(
        [&](TPaletteHandleCore::Event e, bool) {
          if (e == TPaletteHandleCore::Event::PaletteChanged)
            calls.push_back("level");
        });
    c.getCurrentPalette()->addListener([&](TPaletteHandleCore::Event e, bool) {
      if (e == TPaletteHandleCore::Event::PaletteChanged)
        calls.push_back("current");
    });
    c.getCurrentLevelPalette()->notifyPaletteChanged();
    c.getCurrentPalette()->notifyPaletteChanged();  // and back
    EXPECT_EQ(calls, (Calls{"level", "current", "current", "level"}));
  }
  {
    auto h = std::make_unique<TPaletteHandleCore>();
    h->setPalette(palette.getPointer());
    Calls calls;
    h->addListener([&](TPaletteHandleCore::Event e, bool) {
      calls.push_back(std::to_string(int(e)));
      if (e == TPaletteHandleCore::Event::ColorStyleChanged) h.reset();
    });
    TPaletteHandleCore *raw = h.get();
    raw->notifyColorStyleChanged(false);  // the mouse release is not told
    EXPECT_FALSE(h);
    const Calls expected = {
        std::to_string(int(TPaletteHandleCore::Event::BroadcastColorStyleChanged)),
        std::to_string(int(TPaletteHandleCore::Event::ColorStyleChanged))};
    EXPECT_EQ(calls, expected);
  }
}

// The controller's own reactions come before every other listener, and a
// listener may destroy the controller while it switches palettes.
TEST(HandleListeners, PaletteControllerCore) {
  TPaletteP palette = new TPalette();
  {
    PaletteControllerCore c;  // core palette handles
    Calls calls;
    c.getCurrentLevelPalette()->addListener(
        [&](TPaletteHandleCore::Event e, bool) {
          if (e == TPaletteHandleCore::Event::PaletteSwitched)
            calls.push_back(c.getCurrentPalette()->getPalette() == palette.getPointer()
                                ? "level switched, current follows already"
                                : "level switched, current not yet");
        });
    c.getCurrentLevelPalette()->setPalette(palette.getPointer());
    EXPECT_EQ(calls, (Calls{"level switched, current follows already"}));
  }
  {
    auto c = std::make_unique<PaletteControllerCore>();
    bool told = false;
    c->getCurrentPalette()->addListener([&](TPaletteHandleCore::Event e, bool) {
      if (e == TPaletteHandleCore::Event::PaletteSwitched) c.reset();
    });
    c->addListener([&](const PaletteControllerCore::Notification &) { told = true; });
    c->getCurrentLevelPalette()->setPalette(palette.getPointer());
    EXPECT_FALSE(c);
    EXPECT_FALSE(told);  // checkPaletteLock is not told by a destroyed one
  }
}

// The cleanup palette has one owner, its CleanupParameters (it had a
// reference more, never released: known issue 20); the controller holds one
// while its handles show it, so that they do not point at a freed palette
// when the owner dies first, as a scene replaced by another does before the
// handle is told of the new palette.
TEST(HandleListeners, TheCleanupPaletteHasOneOwner) {
  auto params = std::make_unique<CleanupParameters>();
  TPaletteP probe = params->m_cleanupPalette;
  EXPECT_EQ(probe->getRefCount(), 2);  // params and probe

  PaletteControllerCore c;
  c.assignCleanupPalette(probe.getPointer());
  c.editCleanupPalette();
  EXPECT_EQ(c.getCurrentPalette()->getPalette(), probe.getPointer());
  EXPECT_EQ(probe->getRefCount(), 3);  // and the controller

  params.reset();  // the owner goes first
  EXPECT_EQ(probe->getRefCount(), 2);
  EXPECT_EQ(c.getCurrentCleanupPalette()->getPalette(), probe.getPointer());
  EXPECT_TRUE(probe->isCleanupPalette());

  TPaletteP other = new TPalette();
  c.assignCleanupPalette(other.getPointer());
  EXPECT_EQ(c.getCurrentPalette()->getPalette(), other.getPointer());
  EXPECT_EQ(probe->getRefCount(), 1);  // let go of: only the probe is left
  EXPECT_EQ(other->getRefCount(), 2);

  // switched through the handle itself, as the cleanup settings do
  c.getCurrentCleanupPalette()->setPalette(probe.getPointer());
  EXPECT_EQ(c.getCurrentPalette()->getPalette(), probe.getPointer());
  EXPECT_EQ(other->getRefCount(), 1);
  EXPECT_EQ(probe->getRefCount(), 2);
}
