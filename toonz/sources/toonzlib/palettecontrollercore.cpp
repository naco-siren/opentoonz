// TnzLib includes
#include "toonz/preferences.h"
#include "toonz/tpalettehandlecore.h"
#include "tpalette.h"

// TnzBase includes
#include "tenv.h"

#include "toonz/palettecontrollercore.h"

TEnv::IntVar PaletteControllerAutoApplyState("PaletteControllerAutoApplyState",
                                             1);

PaletteControllerCore::PaletteControllerCore(HandleFactory makeHandle)
    : m_currentLevelPalette(0)
    , m_currentCleanupPalette(0)
    , m_currentPalette(0)
    , m_originalCurrentPalette(0)
    , m_colorSample()
    , m_colorAutoApplyEnabled(PaletteControllerAutoApplyState != 0)
    , m_skipCleanupEdit(false) {
  if (!makeHandle) makeHandle = []() { return new TPaletteHandleCore; };
  m_currentLevelPalette   = makeHandle();
  m_currentCleanupPalette = makeHandle();
  m_currentPalette        = makeHandle();

  // the controller's reactions, before anyone else hears of the change
  m_currentCleanupPalette->addListenerFirst(
      [this](TPaletteHandleCore::Event e, bool) {
        // the palette switched from is let go only once the current handle
        // follows the new one (or, in assignCleanupPalette(), later still)
        TPaletteP previous;
        if (e == TPaletteHandleCore::Event::PaletteSwitched) {
          previous            = m_cleanupPaletteRef;
          m_cleanupPaletteRef = m_currentCleanupPalette->getPalette();
        }
        if (e == TPaletteHandleCore::Event::PaletteSwitched ||
            e == TPaletteHandleCore::Event::ColorStyleSwitched)
          editCleanupPalette();
      });
  m_currentLevelPalette->addListenerFirst(
      [this](TPaletteHandleCore::Event e, bool) {
        if (e == TPaletteHandleCore::Event::PaletteSwitched ||
            e == TPaletteHandleCore::Event::ColorStyleSwitched ||
            e == TPaletteHandleCore::Event::PaletteLockChanged)
          editLevelPalette();
      });
}

//-----------------------------------------------------------------------------

PaletteControllerCore::~PaletteControllerCore() {
  delete m_currentLevelPalette;
  delete m_currentCleanupPalette;
  delete m_currentPalette;
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::setCurrentPalette(
    TPaletteHandleCore *paletteHandle) {
  // In case the handle is still the same, update its palette
  if (m_originalCurrentPalette == paletteHandle) {
    if (!paletteHandle) return;
    m_currentPalette->setPalette(paletteHandle->getPalette(),
                                 paletteHandle->getStyleIndex());
    return;
  }

  const auto alive = m_listeners.alive();
  if (m_originalCurrentPalette) {
    m_originalCurrentPalette->disconnectBroadcasts(m_currentPalette);
    m_currentPalette->disconnectBroadcasts(m_originalCurrentPalette);
  }

  m_originalCurrentPalette = paletteHandle;
  if (!paletteHandle) return;

  m_currentPalette->setPalette(paletteHandle->getPalette(),
                               paletteHandle->getStyleIndex());
  if (!*alive) return;  // a listener destroyed the controller

  m_originalCurrentPalette->connectBroadcasts(m_currentPalette);
  m_currentPalette->connectBroadcasts(m_originalCurrentPalette);
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::editLevelPalette() {
  const auto alive = m_listeners.alive();
  setCurrentPalette(m_currentLevelPalette);
  if (!*alive) return;
  notify(Notification(Event::CheckPaletteLock));
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::editCleanupPalette() {
  if (m_skipCleanupEdit) return;
  setCurrentPalette(m_currentCleanupPalette);
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::assignCleanupPalette(TPalette *palette) {
  // the current handle may go on showing the palette switched from until
  // the end (see m_cleanupPaletteRef)
  const TPaletteP previous = m_cleanupPaletteRef;
  if (!Preferences::instance()->isRestoreStyleEditorTabEnabled()) {
    m_currentCleanupPalette->setPalette(palette);
    return;
  }

  // Keep the current style editor target unless the cleanup palette was
  // already being edited.
  const bool editingCleanup =
      (m_originalCurrentPalette == m_currentCleanupPalette);
  const auto alive  = m_listeners.alive();
  m_skipCleanupEdit = true;
  m_currentCleanupPalette->setPalette(palette);
  if (!*alive) return;
  m_skipCleanupEdit = false;

  if (editingCleanup)
    editCleanupPalette();
  else if (!m_originalCurrentPalette)
    editLevelPalette();
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::enableColorAutoApply(bool enabled) {
  if (m_colorAutoApplyEnabled != enabled) {
    m_colorAutoApplyEnabled         = enabled;
    PaletteControllerAutoApplyState = (enabled) ? 1 : 0;
    Notification n(Event::ColorAutoApplyEnabled);
    n.on = m_colorAutoApplyEnabled;
    notify(n);
  }
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::setColorSample(const TPixel32 &color) {
  if (m_colorSample != color) {
    m_colorSample = color;
    Notification n(Event::ColorSampleChanged);
    n.color = m_colorSample;
    notify(n);
  }
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::notifyColorPassivePicked(const TPixel32 &color) {
  Notification n(Event::ColorPassivePicked);
  n.color = color;
  notify(n);
}

//-----------------------------------------------------------------------------

void PaletteControllerCore::notifyStylePassivePicked(const int ink,
                                                     const int paint,
                                                     const int tone) {
  Notification n(Event::StylePassivePicked);
  n.ink   = ink;
  n.paint = paint;
  n.tone  = tone;
  notify(n);
}
