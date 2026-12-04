#include "toonz/tscenehandle.h"

#include "toonz/toonzscene.h"

#include <QTimer>

TSceneHandle::TSceneHandle() {
  addListener([this](const Notification &n) {
    switch (n.event) {
    case Event::SceneSwitched:
      emit sceneSwitched();
      break;
    case Event::SceneChanged:
      emit sceneChanged();
      break;
    case Event::CastChanged:
      emit castChanged();
      break;
    case Event::CastFolderAdded:
      emit castFolderAdded(n.path);
      break;
    case Event::NameSceneChanged:
      emit nameSceneChanged();
      break;
    case Event::PreferenceChanged:
      emit preferenceChanged(QString::fromStdString(n.name));
      break;
    case Event::PixelUnitSelected:
      emit pixelUnitSelected(n.value != 0);
      break;
    case Event::ImportPolicyChanged:
      emit importPolicyChanged(n.value);
      break;
    case Event::RenamePolicyChanged:
      emit renamePolicyChanged(n.value);
      break;
    case Event::ConvertPolicyChanged:
      emit convertPolicyChanged(n.value);
      break;
    }
  });
}

TSceneHandle::~TSceneHandle() {}

void TSceneHandle::disposeScene(ToonzScene *oldscene) {
  QTimer *delayedTimer = new QTimer(this);
  delayedTimer->setSingleShot(true);

  connect(delayedTimer, &QTimer::timeout, [=]() {
    delete oldscene;
    delayedTimer->deleteLater();
  });
  delayedTimer->start(3000);  // 1 sec was enough, but... dunno about toasters
}
