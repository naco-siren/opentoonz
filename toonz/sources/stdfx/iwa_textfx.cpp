#include "iwa_textfx.h"

#include "tparamuiconcept.h"
#include "ttextservice.h"
#include "toonz/withouttext.h"

#include "qtlike.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <memory>

// The text is laid out and drawn by the text service (ttextservice.h) since
// step 19f of doc/nexttoonz_core_noqt.md, with the same calls the fx made to
// Qt before; the font parameter keeps QFont::toString()'s description
// (decision Q19-E (a)). Without a service the fx draws nothing and says so
// once in a render.

//------------------------------------------------------------------

Iwa_TextFx::Iwa_TextFx()
    : m_text(L"Lorem ipsum")
    , m_hAlign(new TIntEnumParam(TTextService::AlignLeft, "Left"))
    , m_center(TPointD(0.0, 0.0))
    , m_width(200.0)
    , m_height(60.0)
    , m_font(new TFontParam())
    , m_textColor(TPixel32::Black)
    , m_boxColor(TPixel32::Transparent)
    , m_showBorder(false) {
  m_targetType->setValue(INPUT_TEXT);

  m_hAlign->addItem(TTextService::AlignRight, "Right");
  m_hAlign->addItem(TTextService::AlignHCenter, "Center");
  m_hAlign->addItem(TTextService::AlignJustify, "Justify");

  m_text->setMultiLineEnabled(true);

  m_center->getX()->setMeasureName("fxLength");
  m_center->getY()->setMeasureName("fxLength");
  m_width->setMeasureName("fxLength");
  m_height->setMeasureName("fxLength");

  m_width->setValueRange(1.0, (std::numeric_limits<double>::max)());
  m_height->setValueRange(1.0, (std::numeric_limits<double>::max)());

  // set the initial font size to 30 (without a text service, the
  // description stays as the parameter has it)
  if (TTextService::Service* service = TTextService::service()) {
    TTextService::Font font;
    font.description = m_font->getValue();
    font.pixelSize   = 30;
    m_font->setValue(service->fontDescription(font), true);
  }

  bindParam(this, "targetType", m_targetType);
  bindParam(this, "columnIndex", m_columnIndex);
  bindParam(this, "text", m_text);
  bindParam(this, "hAlign", m_hAlign);
  bindParam(this, "center", m_center);
  bindParam(this, "width", m_width);
  bindParam(this, "height", m_height);
  bindParam(this, "font", m_font);
  bindParam(this, "textColor", m_textColor);
  bindParam(this, "boxColor", m_boxColor);
  bindParam(this, "showBorder", m_showBorder);
}

//------------------------------------------------------------------

bool Iwa_TextFx::doGetBBox(double frame, TRectD &bBox,
                           const TRenderSettings &ri) {
  bBox = TConsts::infiniteRectD;
  return true;
}

//------------------------------------------------------------------

void Iwa_TextFx::doCompute(TTile &tile, double frame,
                           const TRenderSettings &ri) {
  std::wstring text;
  if (m_targetType->getValue() == INPUT_TEXT)
    text = m_text->getValue();
  else
    text = m_noteLevelStr;
  if (text.empty()) return;

  TTextService::Service* service = TTextService::service();
  if (!service) {
    tile.getRaster()->clear();
    WithoutText::reportInRender(WithoutText::TextFx);
    return;
  }

  // the font as the parameter describes it (QFont::fromString())
  TTextService::Font font;
  font.description = m_font->getValue();

  double fac = sqrt(fabs(ri.m_affine.det()));
  int size   = (int)(fac * std::abs(service->fontPixelSize(font)));

  TPoint center = convert(
      fac * m_center->getValue(frame) -
      (tile.m_pos + tile.getRaster()->getCenterD()) +
      TPointD(ri.m_cameraBox.getLx() / 2.0, ri.m_cameraBox.getLy() / 2.0));

  // a QRect until step 19f (qtlike.h): the sizes truncated, the centre moved
  // as QRect::moveCenter() does
  qtlike::Rect textBoxRect(0, 0, fac * m_width->getValue(frame),
                           fac * m_height->getValue(frame));
  textBoxRect.moveCenter(qtlike::Point(center.x, center.y));
  const TTextService::Rect textBox = {
      double(textBoxRect.left()), double(textBoxRect.top()),
      double(textBoxRect.width()), double(textBoxRect.height())};

  int hAlignFlag = m_hAlign->getValue();

  // For simplification, text will always be "wrapped".
  // If user would like to make the line with no break, they can just expand the
  // boundary or set the smaller font size.
  int flag =
      hAlignFlag | TTextService::AlignVCenter | TTextService::TextWordWrap;

  // the font tried, as a QFont whose pixel size is set again and again
  // (QFont::setPixelSize() ignores a size not above 0)
  TTextService::Font tmpFont = font;
  auto setPixelSize          = [](TTextService::Font& f, int pixelSize) {
    if (pixelSize > 0) f.pixelSize = pixelSize;
  };
  setPixelSize(tmpFont, 100);
  TTextService::Rect bbox = service->boundingRect(tmpFont, textBox, flag, text);

  float ratio = std::min(textBoxRect.width() / bbox.width,
                         textBoxRect.height() / bbox.height);

  // compute the font size which will just fit the item region
  int fontSize = (int)(100.0f * ratio);
  setPixelSize(tmpFont, fontSize);
  bbox = service->boundingRect(tmpFont, textBox, flag, text);
  bool isInRect;
  if (textBoxRect.width() >= bbox.width && textBoxRect.height() >= bbox.height)
    isInRect = true;
  else
    isInRect = false;
  while (1) {
    fontSize += (isInRect) ? 1 : -1;
    if (fontSize <= 0)  // cannot draw
      return;
    if (isInRect && fontSize >= size) break;
    setPixelSize(tmpFont, fontSize);
    bbox = service->boundingRect(tmpFont, textBox, flag, text);

    bool newIsInRect = (textBoxRect.width() >= bbox.width &&
                        textBoxRect.height() >= bbox.height);
    if (isInRect != newIsInRect) {
      if (isInRect) fontSize--;
      break;
    }
  }

  if (size < fontSize) {
    fontSize = size;
  }

  // font.setPixelSize(fontSize): ignored when not above 0, as Qt does
  font.pixelSize = fontSize;
  bbox           = service->boundingRect(font, textBox, flag, text);

  double lineWidth = 0.1 * (double)fontSize;

  // Usually the text bounding box has less horizontal margin than vertical.
  // So here I added more margin to width.
  // (a QImage until step 19f, premultiplied)
  const int imgWidth  = int(bbox.width + (int)(lineWidth * 4));
  const int imgHeight = int(bbox.height + (int)(lineWidth * 2));
  const qtlike::Rect imgRect(0, 0, imgWidth, imgHeight);

  // bbox.moveCenter(img.rect().center())
  const qtlike::Point imgCenter = imgRect.center();
  bbox.x                        = imgCenter.x() - bbox.width / 2;
  bbox.y                        = imgCenter.y() - bbox.height / 2;

  TRaster32P img;
  if (imgWidth > 0 && imgHeight > 0) {
    img = TRaster32P(imgWidth, imgHeight);
    img->clear();
    std::unique_ptr<TTextService::Painter> painter =
        service->paintOn(img, /*premultiplied=*/true);
    TPixel32 boxColor = m_boxColor->getValue(frame);
    TPixel32 color    = m_textColor->getValue(frame);

    if (boxColor.m > 0) painter->fillRect(0, 0, imgWidth, imgHeight, boxColor);

    painter->setPen(color);
    painter->setFont(font);
    painter->drawText(bbox, flag, text);

    if (m_showBorder->getValue()) {
      TTextService::Pen pen;
      pen.color     = color;
      pen.width     = lineWidth;
      pen.miterJoin = true;
      painter->setPen(pen);
      const qtlike::Rect border = imgRect.adjusted(
          lineWidth / 2, lineWidth / 2, -lineWidth / 2, -lineWidth / 2);
      painter->drawRect(border.left(), border.top(), border.width(),
                        border.height());
    }
  }

  TPoint imgRootPos = center - TPoint(imgWidth / 2, imgHeight / 2);

  tile.getRaster()->clear();
  if (!img) return;
  TRaster32P ras32 = (TRaster32P)tile.getRaster();
  TRaster64P ras64 = (TRaster64P)tile.getRaster();
  if (ras32)
    putTextImage<TRaster32P, TPixel32>(ras32, imgRootPos, img);
  else if (ras64)
    putTextImage<TRaster64P, TPixel64>(ras64, imgRootPos, img);
  else
    throw TException("Iwa_TextFx: unsupported Pixel Type");
}

//------------------------------------------------------------------

void Iwa_TextFx::getParamUIs(TParamUIConcept *&concepts, int &length) {
  concepts = new TParamUIConcept[length = 2];

  concepts[0].m_type  = TParamUIConcept::POINT;
  concepts[0].m_label = "Center";
  concepts[0].m_params.push_back(m_center);

  concepts[1].m_type = TParamUIConcept::RECT;
  concepts[1].m_params.push_back(m_width);
  concepts[1].m_params.push_back(m_height);
  concepts[1].m_params.push_back(m_center);
}

//------------------------------------------------------------------

std::string Iwa_TextFx::getAlias(double frame,
                                 const TRenderSettings &info) const {
  std::string alias = getFxType();
  alias += "[";

  std::string paramalias("");
  for (int i = 0; i < getParams()->getParamCount(); ++i) {
    TParam *param = getParams()->getParam(i);
    paramalias += param->getName() + "=" + param->getValueAlias(frame, 3);
  }

  if (m_targetType->getValue() == INPUT_TEXT)
    return alias + "," + std::to_string(getIdentifier()) + paramalias + "]";
  else
    return alias + std::to_string(frame) + "," +
           std::to_string(getIdentifier()) + paramalias + "]";
}

//------------------------------------------------------------------

template <typename RASTER, typename PIXEL>
void Iwa_TextFx::putTextImage(const RASTER srcRas, TPoint& pos,
                              const TRaster32P& img) {
  // the picture's rows from its first byte, as the QImage's scan lines were
  for (int j = 0; j < img->getLy(); j++) {
    int rasY = pos.y + j;
    if (rasY < 0) continue;
    if (srcRas->getLy() <= rasY) break;

    PIXEL* pix            = srcRas->pixels(rasY);
    const TPixel32* img_p = img->pixels(img->getLy() - j - 1);
    for (int i = 0; i < img->getLx(); i++, img_p++) {
      int rasX = pos.x + i;
      if (rasX < 0) continue;
      if (srcRas->getLx() <= rasX) break;

      pix[rasX].r = (typename PIXEL::Channel)(
          img_p->r * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].g = (typename PIXEL::Channel)(
          img_p->g * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].b = (typename PIXEL::Channel)(
          img_p->b * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].m = (typename PIXEL::Channel)(
          img_p->m * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
    }
  }
}

//==============================================================================

FX_PLUGIN_IDENTIFIER(Iwa_TextFx, "iwa_TextFx");