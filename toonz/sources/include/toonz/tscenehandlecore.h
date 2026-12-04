#pragma once

#ifndef TSCENEHANDLECORE_H
#define TSCENEHANDLECORE_H

#include "tcommon.h"
#include "tfilepath.h"
#include "tlistenerlist.h"

#include <functional>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current scene without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TSceneHandle (toonz/tscenehandle.h, toonzqt), which is one of these
// and emits the signals as before.

class ToonzScene;

class DVAPI TSceneHandleCore {
public:
  enum class Event {
    SceneSwitched,
    SceneChanged,
    CastChanged,
    CastFolderAdded,  //!< path: the folder
    NameSceneChanged,
    PreferenceChanged,  //!< name: the preference (UTF-8)
    PixelUnitSelected,  //!< value: on (1) or off (0)
    ImportPolicyChanged,   //!< value: the policy
    RenamePolicyChanged,   //!< value: the policy
    ConvertPolicyChanged   //!< value: the policy
  };
  //! What an event carries; only its event's fields are set.
  struct Notification {
    Event event;
    int value = 0;
    TFilePath path;
    std::string name;
    explicit Notification(Event e) : event(e) {}
  };
  typedef std::function<void(const Notification &notification)> Listener;

  TSceneHandleCore();
  virtual ~TSceneHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  ToonzScene *getScene() const;
  //! The scene switched away from is disposed of (disposeScene).
  void setScene(ToonzScene *scene);

  void notifySceneChanged(bool setDirty = true) {
    if (!notify(Notification(Event::SceneChanged))) return;
    if (setDirty) setDirtyFlag(true);
  }
  void notifySceneSwitched() {
    if (!notify(Notification(Event::SceneSwitched))) return;
    setDirtyFlag(false);
  }
  void notifyCastChange() { notify(Notification(Event::CastChanged)); }
  void notifyCastFolderAdded(const TFilePath &path) {
    Notification n(Event::CastFolderAdded);
    n.path = path;
    notify(n);
  }
  void notifyNameSceneChange() { notify(Notification(Event::NameSceneChanged)); }
  void notifyPreferenceChanged(const std::string &prefName) {
    Notification n(Event::PreferenceChanged);
    n.name = prefName;
    notify(n);
  }
  void notifyPixelUnitSelected(bool on) {
    notifyValue(Event::PixelUnitSelected, on ? 1 : 0);
  }
  void notifyImportPolicyChanged(int policy) {
    notifyValue(Event::ImportPolicyChanged, policy);
  }
  void notifyRenamePolicyChanged(int policy) {
    notifyValue(Event::RenamePolicyChanged, policy);
  }
  void notifyConvertPolicyChanged(int policy) {
    notifyValue(Event::ConvertPolicyChanged, policy);
  }

  void setDirtyFlag(bool dirtyFlag) {
    if (m_dirtyFlag == dirtyFlag) return;
    m_dirtyFlag = dirtyFlag;
    notify(Notification(Event::NameSceneChanged));
  }
  bool getDirtyFlag() const { return m_dirtyFlag; }

protected:
  //! Disposes of the scene setScene() switched away from. Here, at once;
  //! the interface's class deletes it later (signals still on their way
  //! could reach it).
  virtual void disposeScene(ToonzScene *scene);

private:
  bool notify(const Notification &n) { return m_listeners.notify(n); }
  void notifyValue(Event e, int value) {
    Notification n(e);
    n.value = value;
    notify(n);
  }

  ToonzScene *m_scene;
  bool m_dirtyFlag;
  TListenerList<const Notification &> m_listeners;
};

#endif
