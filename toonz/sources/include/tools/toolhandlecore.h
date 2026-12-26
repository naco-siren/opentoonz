#pragma once

#ifndef TOOLHANDLECORE_H
#define TOOLHANDLECORE_H

#include "tcommon.h"
#include "timage.h"
#include "tlistenerlist.h"

#include <chrono>
#include <functional>
#include <string>

// forward declaration
class TTool;

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current tool without Qt, as the other handles are (step 16c of
// doc/nexttoonz_core_noqt.md): the state and what changes it; what was a Qt
// signal is an event for the listeners (tlistenerlist.h: called at once,
// after the state changed, in the order they were added). The interface uses
// ToolHandle (tools/toolhandle.h), which is one of these and emits the
// signals as before.

//=============================================================================
// ToolHandleCore
//-----------------------------------------------------------------------------

class DVAPI ToolHandleCore {
public:
  enum class Event {
    ToolSwitched,
    ToolChanged,
    ToolOptionsBoxChanged,
    ToolEditingFinished,
    //! the tool cursor changed by a short cut key of a tool option
    ToolCursorTypeChanged,
    ToolComboBoxListChanged,  //!< the text: the id of the property
    //! Another tool than the hand is being chosen while the viewer shows the
    //! cleanup preview: the application leaves that preview. Told between the
    //! end of the old tool and the start of the new one.
    LeaveCleanupPreview
  };
  typedef std::function<void(Event event, const std::string &text)> Listener;

  ToolHandleCore();
  virtual ~ToolHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TTool *getTool() const { return m_tool; }
  void setTool(std::string name);
  void setTargetType(int targetType);  // TODO: unused, remove?

  const std::string &getRequestedToolName() const { return m_toolName; }

  // used to change tool for a short while (e.g. while keeping pressed a
  // short-key)
  void storeTool();
  void restoreTool();

  bool isViewerNavigationToolSelected();

  // used to set a tool that is not listed in the toolbar (e.g. the
  // ShiftTraceTool).
  void setPseudoTool(std::string name);
  void unsetPseudoTool();
  void setToolBusy(bool value);
  bool isToolBusy() { return m_toolIsBusy; }

  /*! Notify tool parameters change (out of toolOption bar).*/
  void notifyToolChanged() { notify(Event::ToolChanged); }
  void notifyToolOptionsBoxChanged() { notify(Event::ToolOptionsBoxChanged); }
  void notifyToolCursorTypeChanged() { notify(Event::ToolCursorTypeChanged); }
  void notifyToolComboBoxListChanged(const std::string &id) {
    notify(Event::ToolComboBoxListChanged, id);
  }

  void onImageChanged(TImage::Type type);
  void updateMatrix();

private:
  void notify(Event event, const std::string &text = std::string()) {
    m_listeners.notify(event, text);
  }

  TTool *m_tool;
  std::string m_toolName;
  int m_toolTargetType;

  std::string m_storedToolName;
  std::chrono::steady_clock::time_point m_storedToolTime;
  std::string m_oldToolName;
  bool m_toolIsBusy;

  TListenerList<Event, const std::string &> m_listeners;
};

#endif  // TOOLHANDLECORE_H
