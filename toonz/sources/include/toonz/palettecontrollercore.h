#pragma once

#ifndef PALETTECONTROLLERCORE_H
#define PALETTECONTROLLERCORE_H

// TnzCore includes
#include "tcommon.h"
#include "tlistenerlist.h"
#include "tpixel.h"
#include "tsmartpointer.h"

#include <functional>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TPaletteHandleCore;
class TPalette;
typedef TSmartPointerT<TPalette> TPaletteP;

//=============================================================================
// PaletteControllerCore
//-----------------------------------------------------------------------------

//! Which palette the style editor edits (step 16d of
//! doc/nexttoonz_core_noqt.md, decision Q16-A (b)): the current level's,
//! the cleanup's, and the current one, which follows the one of the two
//! last switched (and broadcasts to it, both ways). Without Qt; the
//! interface uses PaletteController (toonz/palettecontroller.h, toonzqt),
//! which is one of these with the Qt signals of before and Qt palette
//! handles. What were its Qt signals are events for its listeners
//! (tlistenerlist.h); its own reactions to its handles run before anyone
//! else hears of them, as its Qt connections, made first, did.
class DVAPI PaletteControllerCore {
public:
  enum class Event {
    ColorAutoApplyEnabled,  //!< on: whether it is enabled
    ColorSampleChanged,     //!< color: the sample
    CheckPaletteLock,
    ColorPassivePicked,  //!< color: the color picked
    StylePassivePicked   //!< ink, paint, tone
  };
  //! What an event carries; only its event's fields are set.
  struct Notification {
    Event event;
    bool on = false;
    TPixel32 color;
    int ink = 0, paint = 0, tone = 0;
    explicit Notification(Event e) : event(e) {}
  };
  typedef std::function<void(const Notification &notification)> Listener;

  //! Makes the controller's three palette handles (the interface's makes
  //! its Qt ones); by default core ones.
  typedef std::function<TPaletteHandleCore *()> HandleFactory;

  explicit PaletteControllerCore(HandleFactory makeHandle = HandleFactory());
  virtual ~PaletteControllerCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TPaletteHandleCore *getCurrentLevelPalette() const {
    return m_currentLevelPalette;
  }

  TPaletteHandleCore *getCurrentCleanupPalette() const {
    return m_currentCleanupPalette;
  }

  TPaletteHandleCore *getCurrentPalette() const { return m_currentPalette; }

  void setCurrentPalette(TPaletteHandleCore *paletteHandle);

  void assignCleanupPalette(TPalette *palette);

  void enableColorAutoApply(bool enabled);
  bool isColorAutoApplyEnabled() const { return m_colorAutoApplyEnabled; }

  void setColorSample(const TPixel32 &color);
  TPixel32 getColorSample() const { return m_colorSample; }

  void notifyColorPassivePicked(const TPixel32 &color);
  void notifyStylePassivePicked(const int ink, const int paint,
                                const int tone);

  void editLevelPalette();
  void editCleanupPalette();

private:
  void notify(const Notification &n) { m_listeners.notify(n); }

  TPaletteHandleCore *m_currentLevelPalette;  //!< (\p owned) Handle to the palette
                                              //! of the current level.
  TPaletteHandleCore *m_currentCleanupPalette;  //!< (\p owned) Handle to the
                                                //! cleanup palette.
  TPaletteHandleCore *m_currentPalette;  //!< (\p owned) Handle to the palette
                                         //! of the style editor.
  TPaletteHandleCore *m_originalCurrentPalette;  //!< Pointer to the \a original
                                                 //! handle of the current one.
  //! A reference on the palette of the cleanup handle (and of the current
  //! one, while it follows the cleanup handle): the handles hold plain
  //! pointers, and the palette's owner (the CleanupParameters of a scene)
  //! may die first, as when a scene replaces another before the handle is
  //! told of the new palette (known issue 20).
  TPaletteP m_cleanupPaletteRef;
  TPixel32 m_colorSample;
  bool m_colorAutoApplyEnabled;
  bool m_skipCleanupEdit;
  TListenerList<const Notification &> m_listeners;
};

#endif
