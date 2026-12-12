#include "iwa_timecodefx.h"

#include "tparamuiconcept.h"

#include "ttextservice.h"
#include "toonz/withouttext.h"

#include <climits>
#include <cstdlib>
#include <memory>

// The time code is measured and drawn by the text service (ttextservice.h)
// since step 19f of doc/nexttoonz_core_noqt.md, with the same calls the fx
// made to Qt before. Without a service the fx draws nothing and says so once
// in a render.
//------------------------------------------------------------------

Iwa_TimeCodeFx::Iwa_TimeCodeFx()
    : m_displayType(new TIntEnumParam(TYPE_HHMMSSFF, "HH;MM;SS;FF"))
    , m_frameRate(24)
    , m_startFrame(0)
    , m_position(TPointD(0.0, 0.0))
    , m_size(25)
    , m_textColor(TPixel32::White)
    , m_showBox(true)
    , m_boxColor(TPixel32::Black) {
  m_displayType->addItem(TYPE_HHMMSSFF2, "HH:MM:SS:FF");
  m_displayType->addItem(TYPE_FRAME, "Frame Number");
  m_position->getX()->setMeasureName("fxLength");
  m_position->getY()->setMeasureName("fxLength");
  m_size->setMeasureName("fxLength");
  m_size->setValueRange(0.1, (std::numeric_limits<double>::max)());

  bindParam(this, "displayType", m_displayType);
  bindParam(this, "frameRate", m_frameRate);
  bindParam(this, "startFrame", m_startFrame);
  bindParam(this, "position", m_position);
  bindParam(this, "size", m_size);
  bindParam(this, "textColor", m_textColor);
  bindParam(this, "showBox", m_showBox);
  bindParam(this, "boxColor", m_boxColor);
}

//------------------------------------------------------------------

bool Iwa_TimeCodeFx::doGetBBox(double frame, TRectD &bBox,
                               const TRenderSettings &ri) {
  bBox = TConsts::infiniteRectD;
  return true;
}

//------------------------------------------------------------------

void Iwa_TimeCodeFx::doCompute(TTile &tile, double frame,
                               const TRenderSettings &ri) {
  double fac   = sqrt(fabs(ri.m_affine.det()));
  int size     = (int)(fac * fabs(m_size->getValue(frame)));
  TPoint point = convert(
      fac * m_position->getValue(frame) -
      (tile.m_pos + tile.getRaster()->getCenterD()) +
      TPointD(ri.m_cameraBox.getLx() / 2.0, ri.m_cameraBox.getLy() / 2.0));
  TTextService::Service* service = TTextService::service();
  if (!service) {
    tile.getRaster()->clear();
    WithoutText::reportInRender(WithoutText::TimeCodeFx);
    return;
  }

  // QFont(family, size) in points, of normal weight
  TTextService::Font font;
#ifdef _WIN32
  font.family = L"Arial";
#else
  font.family = L"Helvetica";
#endif
  font.familyAndPointSize  = true;
  font.pointSize           = size;
  font.weight              = 50;  // QFont::Normal
  std::wstring timeCodeStr = getTimeCodeStr(frame, ri);
  TTextService::Metrics fm = service->metrics(font, timeCodeStr);
  int width                = fm.horizontalAdvance;
  int height               = fm.height;

  // a QImage until step 19f, not premultiplied: none when a side is 0
  TRaster32P img;
  if (width > 0 && height > 0) {
    img = TRaster32P(width, height);
    if (m_showBox->getValue()) {
      TPixel32 boxColor = m_boxColor->getValue(frame);
      img->fill(boxColor);
    } else
      img->clear();

    std::unique_ptr<TTextService::Painter> painter =
        service->paintOn(img, /*premultiplied=*/false);
    TPixel32 color = m_textColor->getValue(frame);
    painter->setPen(color);
    painter->setFont(font);
    painter->drawText(0, fm.ascent, timeCodeStr);
  }

  tile.getRaster()->clear();
  if (!img) return;
  TRaster32P ras32 = (TRaster32P)tile.getRaster();
  TRaster64P ras64 = (TRaster64P)tile.getRaster();
  if (ras32)
    putTimeCodeImage<TRaster32P, TPixel32>(ras32, point, img);
  else if (ras64)
    putTimeCodeImage<TRaster64P, TPixel64>(ras64, point, img);
  else
    throw TException("Iwa_TimeCodeFx: unsupported Pixel Type");
}

//------------------------------------------------------------------

void Iwa_TimeCodeFx::getParamUIs(TParamUIConcept *&concepts, int &length) {
  concepts = new TParamUIConcept[length = 1];

  concepts[0].m_type  = TParamUIConcept::POINT;
  concepts[0].m_label = "Position";
  concepts[0].m_params.push_back(m_position);
}

//------------------------------------------------------------------

std::string Iwa_TimeCodeFx::getAlias(double frame,
                                     const TRenderSettings &info) const {
  std::string alias = getFxType();
  alias += "[";

  std::string paramalias("");
  for (int i = 0; i < getParams()->getParamCount(); ++i) {
    TParam *param = getParams()->getParam(i);
    paramalias += param->getName() + "=" + param->getValueAlias(frame, 3);
  }

  return alias + std::to_string(frame) + "," + std::to_string(getIdentifier()) +
         paramalias + "]";
}

//------------------------------------------------------------------

namespace {
// QString::number(value).rightJustified(width, '0')
std::wstring zeroPadded(int value, int width) {
  std::wstring s = std::to_wstring(value);
  if ((int)s.size() < width) s.insert(0, width - s.size(), L'0');
  return s;
}
}  // namespace

std::wstring Iwa_TimeCodeFx::getTimeCodeStr(double frame,
                                            const TRenderSettings& ri) {
  int f = (int)frame + m_startFrame->getValue();

  if (m_displayType->getValue() != TYPE_FRAME) {
    std::wstring separator =
        (m_displayType->getValue() == TYPE_HHMMSSFF ? L";" : L":");
    bool neg = (f < 0);
    f        = abs(f);
    int fps  = m_frameRate->getValue();
    int hh   = f / (fps * 60 * 60);
    f -= hh * fps * 60 * 60;
    int mm = f / (fps * 60);
    f -= mm * fps * 60;
    int ss = f / fps;
    int ff = f % fps;
    return std::wstring((neg) ? L"-" : L"") + zeroPadded(hh, 2) + separator +
           zeroPadded(mm, 2) + separator + zeroPadded(ss, 2) + separator +
           zeroPadded(ff, 2);
  } else {   // TYPE_FRAMENUMBER
    f += 1;  // starting from "000001" with no frame offset.
    return std::wstring((f < 0) ? L"-" : L"") + zeroPadded(abs(f), 6);
  }
}

//------------------------------------------------------------------

template <typename RASTER, typename PIXEL>
void Iwa_TimeCodeFx::putTimeCodeImage(const RASTER srcRas, TPoint& pos,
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

FX_PLUGIN_IDENTIFIER(Iwa_TimeCodeFx, "iwa_TimeCodeFx");
