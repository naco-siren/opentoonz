#pragma once

#ifndef SHELLPLAYBACK_H
#define SHELLPLAYBACK_H

// Which frame is the current one while the scene plays, and the range it
// plays: the rules of the Qt application's FlipConsole for a viewer. No window
// system and no clock: whoever has one says what time it is, and that is the
// sound's while there is one (shellsound.h).

#include "shell/shellapplication.h"

#include "toonz/tsheetcmd.h"

#include <functional>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI ShellPlayback {
public:
  //! \p changed: it plays, or no longer; or the range is another. The frames
  //! themselves are the frame handle's to tell.
  ShellPlayback(ShellApplication &app, std::function<void()> changed);
  ~ShellPlayback();
  ShellPlayback(const ShellPlayback &)            = delete;
  ShellPlayback &operator=(const ShellPlayback &) = delete;

  enum class How { Once, Loop };
  //! \p now, here and below: in seconds, from any moment on. Begins at the
  //! current frame, or if that is the last one, or out of the range, at the
  //! first. While it plays: stops it, whichever \p how.
  void play(How how, double now);
  //! Where it is.
  void stop();
  bool isPlaying() const;
  How how() const { return m_how; }

  //! Goes on to the frame that is due; to be called at every refresh of the
  //! screen, or at due(), but not before the frame that is current is all on
  //! screen. Frames there was no time for are left out, as the Qt application
  //! does not (it plays slower), but the last one never is. After that one it
  //! stops, on it or back on the first, as the preferences say.
  void tick(double now);
  //! When there is something to do for tick() again.
  double due() const;
  //! When what is current was.
  double since() const { return m_since; }
  //! Frames in a second: the scene's.
  double rate() const;
  //! After more than a second in which it could not go on: from there (as the
  //! system's clock has it), or where it would be, for a sound that did.
  enum class Late { Forgiven, MadeUp };
  void setLate(Late late) { m_late = late; }

  // The part of the scene that is played, which is also what is previewed.
  // Both ends belong to it. In the history.

  struct Range {
    int from = 0, to = -1;
    bool isEmpty() const { return from > to; }
  };
  //! What it goes through: that, or all; of a level that is edited alone, its
  //! drawings.
  Range played() const;
  //! Empty: none is set, all of it plays.
  Range range() const;
  //! That end; without a range the other one is that of the scene. An end
  //! that goes past the other takes it along.
  void setFrom(int row);
  void setTo(int row);
  void clearRange();

  //! The pointer, on one of the two ends: those of the range, or without one
  //! the scene's, which that sets. False: neither is on this row.
  bool press(int row);
  void drag(int row);
  void release();
  bool isDragging() const { return m_isPressed; }

private:
  ShellApplication &m_app;
  std::function<void()> m_changed;
  int m_sceneListener, m_frameListener;

  How m_how      = How::Once;
  double m_since = 0;  // when the frame that is current was due
  Late m_late    = Late::Forgiven;

  bool m_isPressed = false, m_isFromPressed = false;
  TSheetCmd::PlayRange m_before;  // of the press
  Range m_told;

  void show(int frame);
  void setEnd(int row, bool isFrom);
  void sceneChanged();
};

#endif
