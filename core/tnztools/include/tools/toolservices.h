#pragma once

#ifndef TOOLSERVICES_H
#define TOOLSERVICES_H

// What the tools ask of the interface, besides the viewer they draw in
// (tools/toolviewport.h) and the application's handles: questions, a menu,
// icons to make again, a cursor's picture. The Qt program's is in tnztoolsqt.

#include "tfilepath.h"
#include "traster.h"
#include "tcommon.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TXshLevel;
class TStageObjectSpline;
class StrokeSelection;
class TypeTool;
class TypeToolWindow;

//! Every answer comes through a function: before the question returns, as Qt's
//! modal boxes do, or later. A tool must not count on either; what the answer
//! acts on may have changed meanwhile.
//! Without an interface, nobody answers: every question is dismissed.
class DVAPI TToolServices {
public:
  virtual ~TToolServices();

  //! \p answer gets the number of the button, from 1; 0: dismissed.
  //! \p defaultButton counts from 0.
  virtual void ask(const std::wstring &question,
                   const std::vector<std::wstring> &buttons, int defaultButton,
                   std::function<void(int button)> answer);

  //! The same with a box to tick, "remember my choice", in a warning.
  struct RememberedQuestion {
    std::wstring title, question, remember;
    std::vector<std::wstring> buttons;
    int defaultButton = 0;
  };
  virtual void askRemembered(
      const RememberedQuestion &question,
      std::function<void(int button, bool remember)> answer);

  //! A menu where the pointer is, the item \p current highlighted; \p answer
  //! gets the item's index; -1: dismissed.
  virtual void choose(const std::vector<std::wstring> &items, int current,
                      std::function<void(int item)> answer);

  //! Tells the user, who has only to read it.
  virtual void warn(const std::wstring &title, const std::wstring &text) {}

  //! A few words by the pointer, for a while.
  virtual void showHint(const std::wstring &text, int msecs) {}

  //! Saves the strokes selected as a custom vector brush, by the name the
  //! user gives; or where the user says.
  virtual void saveVectorBrush(StrokeSelection *selection) {}
  virtual void saveVectorSelectionAs(StrokeSelection *selection) {}

  //! Lets the interface do what waits for the tool to come back (redrawing),
  //! what the user does only if \p userInputToo.
  virtual void handlePendingEvents(bool userInputToo) {}

  //! The images changed: their icons are to be made again.
  virtual void levelIconsChanged(TXshLevel *level,
                                 const std::vector<TFrameId> &fids) {}
  void levelIconChanged(TXshLevel *level, const TFrameId &fid) {
    levelIconsChanged(level, std::vector<TFrameId>(1, fid));
  }
  virtual void splineIconChanged(TStageObjectSpline *spline) {}
  virtual void sceneIconChanged() {}

  //! A cursor (tools/cursors.h) as a picture, its first row the top one, for
  //! a screen of \p devPixRatio; the hot spot from the bottom left corner. Null
  //! if the interface has none.
  virtual TRaster32P cursorPicture(int cursorId, double devPixRatio,
                                   TPointD &hotSpot) {
    return TRaster32P();
  }

  //! What the user has set in the tools and is kept with the program's
  //! settings, by the names it has there.
  virtual bool savedFlag(const std::string &name, bool defaultValue) {
    return defaultValue;
  }
  virtual void saveFlag(const std::string &name, bool value) {}

  //! The window of the type tool's text history (typetool.h), not open yet;
  //! null: the interface has none.
  virtual std::unique_ptr<TypeToolWindow> makeTypeToolWindow(TypeTool &tool);

  static TToolServices *instance();
  //! \p services must live as long as the program; nullptr: the default.
  static void install(TToolServices *services);
};

#endif
