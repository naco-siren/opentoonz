#include "toonz/tscenehandlecore.h"

#include "toonz/toonzscene.h"

//=============================================================================
// TSceneHandleCore
//-----------------------------------------------------------------------------

TSceneHandleCore::TSceneHandleCore() : m_scene(0), m_dirtyFlag(false) {}

//-----------------------------------------------------------------------------

TSceneHandleCore::~TSceneHandleCore() {}

//-----------------------------------------------------------------------------

ToonzScene *TSceneHandleCore::getScene() const { return m_scene; }

//-----------------------------------------------------------------------------

void TSceneHandleCore::setScene(ToonzScene *scene) {
  if (m_scene == scene) return;
  ToonzScene *oldscene = m_scene;
  m_scene              = scene;
  if (m_scene && !notify(Notification(Event::SceneSwitched))) {
    // a listener destroyed this handle: no one to dispose of the old scene
    // later
    delete oldscene;
    return;
  }

  if (oldscene) disposeScene(oldscene);
}

//-----------------------------------------------------------------------------

void TSceneHandleCore::disposeScene(ToonzScene *scene) { delete scene; }
