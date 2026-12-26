#include "tools/toolhandlecore.h"

#include "tools/tool.h"
#include "tools/toolcommandids.h"
#include "toonz/preferences.h"
#include "toonz/stage2.h"
#include "toonz/tcommandtable.h"

//=============================================================================
// ToolHandleCore
//-----------------------------------------------------------------------------

ToolHandleCore::ToolHandleCore()
    : m_tool(0), m_toolTargetType(TTool::NoTarget), m_toolIsBusy(false) {}

//-----------------------------------------------------------------------------

ToolHandleCore::~ToolHandleCore() {}

//-----------------------------------------------------------------------------

void ToolHandleCore::setTool(std::string name) {
  const bool toolNameChanged = m_toolName != name;
  m_oldToolName = m_toolName = name;

  TTool *tool =
      TTool::getTool(m_toolName, (TTool::ToolTargetType)m_toolTargetType);
  if (tool == m_tool) {
    // Different requested tools can share the same placeholder instance.
    // Refresh the UI without reactivating an already active tool.
    if (m_tool && toolNameChanged) notify(Event::ToolSwitched);
    return;
  }

  if (m_tool) m_tool->onDeactivate();

  // Camera test uses the automatically activated CameraTestTool
  if (name != "T_CameraTest" && CameraTestCheck::instance()->isEnabled())
    CameraTestCheck::instance()->setIsEnabled(false);

  m_tool = tool;

  if (name != T_Hand && CleanupPreviewCheck::instance()->isEnabled()) {
    // When using a tool, you have to exit from cleanup preview mode
    TCommandTable::instance()->execute("MI_CleanupPreview");
  }

  if (m_tool)  // Should always enter
  {
    m_tool->onActivate();
    notify(Event::ToolSwitched);
  }
}

//-----------------------------------------------------------------------------

void ToolHandleCore::storeTool() {
  // navigation tools will not be stored
  if (!isViewerNavigationToolSelected()) {
    m_storedToolName = m_toolName;
    m_storedToolTime = std::chrono::steady_clock::now();
  }
}

//-----------------------------------------------------------------------------

void ToolHandleCore::restoreTool() {
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - m_storedToolTime);
  // navigation tools will always return to the stored one even if the key press
  // time is short
  if (m_storedToolName != m_toolName && m_storedToolName != "" &&
      (elapsed.count() > Preferences::instance()->getTempToolSwitchTimer() ||
       isViewerNavigationToolSelected())) {
    setTool(m_storedToolName);
  }
}

//-----------------------------------------------------------------------------

bool ToolHandleCore::isViewerNavigationToolSelected() {
  return m_toolName == T_RotateView || m_toolName == T_ZoomView ||
         m_toolName == T_HandView;
}

//-----------------------------------------------------------------------------

void ToolHandleCore::setPseudoTool(std::string name) {
  const std::string oldToolName = m_oldToolName;
  setTool(name);
  m_oldToolName = oldToolName;
}

//-----------------------------------------------------------------------------

void ToolHandleCore::unsetPseudoTool() {
  if (m_toolName != m_oldToolName) setTool(m_oldToolName);
}

//-----------------------------------------------------------------------------

void ToolHandleCore::setToolBusy(bool value) {
  m_toolIsBusy = value;
  if (!m_toolIsBusy) notify(Event::ToolEditingFinished);
}

//-----------------------------------------------------------------------------

void ToolHandleCore::onImageChanged(TImage::Type imageType) {
  TTool::ToolTargetType targetType = TTool::EmptyTarget;

  switch (imageType) {
  case TImage::RASTER:
    targetType = TTool::RasterImage;
    break;
  case TImage::TOONZ_RASTER:
    targetType = TTool::ToonzImage;
    break;
  case TImage::MESH:
    targetType = TTool::MeshImage;
    break;
  case TImage::META:
    targetType = TTool::MetaImage;
    break;
  case TImage::VECTOR:
    targetType = TTool::VectorImage;
    break;
  default:
    targetType = TTool::EmptyTarget;
    break;
  }

  if (targetType != m_toolTargetType) {
    m_toolTargetType = targetType;
    setTool(m_toolName);
  }

  if (m_tool) {
    m_tool->updateMatrix();
    m_tool->onImageChanged();
  }
}

//-----------------------------------------------------------------------------

void ToolHandleCore::updateMatrix() {
  if (m_tool) m_tool->updateMatrix();
}
