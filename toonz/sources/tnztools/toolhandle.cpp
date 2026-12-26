#include "tools/toolhandle.h"

#include "toonzqt/menubarcommand.h"

#include <QAction>

//=============================================================================
// ToolHandle
//-----------------------------------------------------------------------------

ToolHandle::ToolHandle() {
  addListener([this](Event event, const std::string &text) {
    switch (event) {
    case Event::ToolSwitched:
      emit toolSwitched();
      break;
    case Event::ToolChanged:
      emit toolChanged();
      break;
    case Event::ToolOptionsBoxChanged:
      emit toolOptionsBoxChanged();
      break;
    case Event::ToolEditingFinished:
      emit toolEditingFinished();
      break;
    case Event::ToolCursorTypeChanged:
      emit toolCursorTypeChanged();
      break;
    case Event::ToolComboBoxListChanged:
      emit toolComboBoxListChanged(text);
      break;
    case Event::LeaveCleanupPreview: {
      QAction *act = CommandManager::instance()->getAction("MI_CleanupPreview");
      if (act) CommandManager::instance()->execute(act);
      break;
    }
    }
  });
}

//-----------------------------------------------------------------------------

ToolHandle::~ToolHandle() {}

//-----------------------------------------------------------------------------

void ToolHandle::setTool(const QString &name) {
  ToolHandleCore::setTool(name.toStdString());
}

//-----------------------------------------------------------------------------

void ToolHandle::setPseudoTool(const QString &name) {
  ToolHandleCore::setPseudoTool(name.toStdString());
}

//-----------------------------------------------------------------------------

QString ToolHandle::getRequestedToolName() const {
  return QString::fromStdString(ToolHandleCore::getRequestedToolName());
}

//-----------------------------------------------------------------------------

void ToolHandle::onImageChanged(TImage::Type type) {
  ToolHandleCore::onImageChanged(type);
}

//-----------------------------------------------------------------------------

void ToolHandle::updateMatrix() { ToolHandleCore::updateMatrix(); }
