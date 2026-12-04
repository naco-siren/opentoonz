#pragma once

#ifndef TSCENEHANDLE_H
#define TSCENEHANDLE_H

#include "toonz/tscenehandlecore.h"

#include <QObject>
#include <QString>

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current scene for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TSceneHandleCore (toonz/tscenehandlecore.h, toonzlib, no Qt) with
// the Qt signals TSceneHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TSceneHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TSceneHandle final : public QObject, public TSceneHandleCore {
  Q_OBJECT

public:
  TSceneHandle();
  ~TSceneHandle();

  using TSceneHandleCore::setDirtyFlag;
  void notifyPreferenceChanged(const QString &prefName) {
    TSceneHandleCore::notifyPreferenceChanged(prefName.toStdString());
  }

protected:
  //! Three seconds later on the event loop, as always: prevents memory
  //! corruption caused by delayed signals writing into the discarded old
  //! scene while that memory was freed (OT had a chance of crashing when the
  //! project or the scene changed rapidly). Not the best solution, but "it
  //! just works".
  void disposeScene(ToonzScene *scene) override;

public slots:
  void setDirtyFlag() { TSceneHandleCore::setDirtyFlag(true); }

signals:
  void sceneSwitched();
  void sceneChanged();
  void castChanged();
  void castFolderAdded(const TFilePath &path);
  void nameSceneChanged();
  void preferenceChanged(const QString &prefName);
  void pixelUnitSelected(bool on);
  void importPolicyChanged(int policy);
  void renamePolicyChanged(int policy);
  void convertPolicyChanged(int policy);
};

#endif
