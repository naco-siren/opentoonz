#pragma once

#ifndef SHELLTEXT_H
#define SHELLTEXT_H

// The letters the tools draw on a native shell's canvas, by the platform's
// text service (ttextservice.h): the size of the Qt application's.

#include "toonz/viewer/toolpainter.h"
#include "toonz/viewer/vieweroverlay.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI ShellText final : public TToolPainter::Shell {
public:
  //! \p service is kept, not copied.
  explicit ShellText(TTextService::Service &service);

  //! The same letters for what is drawn around the scene.
  const ViewerOverlay::TextPainter &overlay() const { return m_draw; }

  void drawText(TToolPainter &painter, const TPointD &pos,
                const std::string &text) override;
  double textWidth(const std::string &text) override;

private:
  TTextService::Service &m_service;
  ViewerOverlay::TextPainter m_draw;
};

#endif
