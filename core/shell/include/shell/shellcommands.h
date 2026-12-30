#pragma once

#ifndef SHELLCOMMANDS_H
#define SHELLCOMMANDS_H

// The commands of the menus that are for what is selected, whatever that is:
// cells of the timeline, layers, or strokes, a piece of a drawing, control
// points, whose own commands these are (TSelection::enableCommands()). By the
// names that the selections have for them ("MI_Cut"). And those that make a new
// layer ("MI_NewVectorLevel"), for which nothing has to be.

#include "shell/shelllayers.h"
#include "shell/shelltimeline.h"

#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI ShellCommands {
public:
  ShellCommands(ShellApplication &app, ShellTimeline &timeline,
                ShellLayers &layers)
      : m_app(app), m_timeline(timeline), m_layers(layers) {}

  //! What is selected has such a command.
  bool isEnabled(const std::string &id) const;
  //! Nothing, if it is not. If the user should know why it did nothing, that
  //! is in the result.
  TCmdResult execute(const std::string &id);

private:
  ShellApplication &m_app;
  ShellTimeline &m_timeline;
  ShellLayers &m_layers;
};

#endif
