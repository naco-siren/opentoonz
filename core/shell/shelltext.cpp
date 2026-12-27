#include "shell/shelltext.h"

#include "tconvert.h"
#include "ttextservice.h"

ShellText::ShellText(TTextService::Service &service)
    : m_service(service), m_draw(ViewerOverlay::textBy(service)) {}

void ShellText::drawText(TToolPainter &painter, const TPointD &pos,
                         const std::string &text) {
  const TCanvasColor color = painter.color();
  m_draw(painter.canvas(), pos, 1, text, color);
}

// As textBy() draws: a font of 10 units. Measured larger, as the service
// answers in whole pixels.
double ShellText::textWidth(const std::string &text) {
  TTextService::Font font;
  font.pixelSize = 100;
  return 0.1 * m_service.metrics(font, ::to_wstring(text)).horizontalAdvance;
}
