#pragma once

#ifndef TOOLEHANDLE_H
#define TOOLEHANDLE_H

#include "tools/toolhandlecore.h"

#include <QObject>
#include <QString>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLSQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================
// ToolHandle
//-----------------------------------------------------------------------------

// The current tool for the interface: ToolHandleCore (no Qt) with the Qt
// signals ToolHandle always had, emitted by a listener this object adds to
// itself first, so at the same moments and in the same order as before, and
// the names of the tools as QStrings. The program's one is one of these.

class DVAPI ToolHandle final : public QObject, public ToolHandleCore {
  Q_OBJECT

public:
  ToolHandle();
  ~ToolHandle();

  void setTool(const QString &name);
  void setPseudoTool(const QString &name);
  QString getRequestedToolName() const;

signals:
  void toolComboBoxListChanged(std::string);
  void toolSwitched();
  void toolChanged();
  void toolOptionsBoxChanged();
  void toolEditingFinished();
  // used for changing the tool cursor when the options changed with short cut
  // keys assigned for tool options.
  void toolCursorTypeChanged();

public slots:
  void onImageChanged(TImage::Type type);
  void updateMatrix();
};

#endif  // TOOLEHANDLE_H
