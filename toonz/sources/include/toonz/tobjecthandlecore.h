#pragma once

#ifndef TOBJECTHANDLECORE_H
#define TOBJECTHANDLECORE_H

#include "tcommon.h"
#include "tlistenerlist.h"
#include "toonz/tstageobjectid.h"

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

// The current stage object without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TObjectHandle (toonz/tobjecthandle.h, toonzqt), which is one of these
// and emits the signals as before.

class TVectorImage;
class TStageObjectSpline;

/*!
  Mantiene un riferimento ad un particolare oggetto (da editare)
  L'oggetto e' una objectId : puo' essere il tavolo, la camera, una colonna o
  una pegbar propriamente detta.
  Puo' anche essere la spline associata all'oggetto
*/
class DVAPI TObjectHandleCore {
public:
  enum class Event {
    ObjectSwitched,
    ObjectChanged,  //!< the value: whether it is being dragged
    SplineChanged
  };
  typedef std::function<void(Event event, bool value)> Listener;

  TObjectHandleCore();
  virtual ~TObjectHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TStageObjectId getObjectId();
  void setObjectId(TStageObjectId objectId);

  void notifyObjectIdChanged(bool isDragging) {
    m_listeners.notify(Event::ObjectChanged, isDragging);
  }
  void notifyObjectIdSwitched() {
    m_listeners.notify(Event::ObjectSwitched, false);
  }

  bool isSpline() const { return m_isSpline; }
  void setIsSpline(bool isSpline);

  TVectorImage *getSplineImage() const { return m_splineImage; }
  void setSplineObject(TStageObjectSpline *splineObject);

  void commitSplineChanges();

private:
  TStageObjectId m_objectId;
  bool m_isSpline;
  TVectorImage *m_splineImage;
  TStageObjectSpline *m_currentSpline;
  TListenerList<Event, bool> m_listeners;
};

#endif
