#include "typetool.h"

#include "tools/cursors.h"
#include "tools/toolhandlecore.h"
#include "tools/toolservices.h"
#include "tools/toolutils.h"

#include "toonz/fillinginformation.h"
#include "toonz/stage.h"
#include "toonz/toonzimageutils.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tselection.h"
#include "toonz/ttileset.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevelhandlecore.h"

#include "tcurves.h"
#include "tenv.h"
#include "tmathutil.h"
#include "tregion.h"
#include "trop.h"
#include "tstroke.h"
#include "ttranslatabletext.h"
#include "tundo.h"
#include "tvectorrenderdata.h"

#include <algorithm>
#include <cmath>

using namespace ToolUtils;
using namespace TypeToolText;
using TTextOutlines::Path;

namespace {

TEnv::StringVar EnvCurrentFont("CurrentFont", "MS UI Gothic");

//! Pixels around the text, in its box.
const double cBorderSize = 15;

//---------------------------------------------------------
//
// helper functions
//
//---------------------------------------------------------

void paintRegion(TRegion *region, int styleId, bool paint) {
  UINT j, regNum = region->getSubregionCount();
  if (paint) region->setStyle(styleId);

  for (j = 0; j < regNum; j++)
    paintRegion(region->getSubregion(j), styleId, !paint);
}

//---------------------------------------------------------

void paintChar(const TVectorImageP &image, int styleId) {
  UINT j;
  UINT strokeNum = image->getStrokeCount();
  for (j = 0; j < strokeNum; j++) image->getStroke(j)->setStyle(styleId);

  image->enableRegionComputing(true, true);
  image->findRegions();

  UINT regNum = image->getRegionCount();
  for (j = 0; j < regNum; j++) paintRegion(image->getRegion(j), styleId, true);
}

//---------------------------------------------------------

//! A stroke for every contour of \p path, closed, without thickness.
void addContours(const TVectorImageP &image, const Path &path) {
  std::vector<TThickPoint> points;
  const auto finishContour = [&]() {
    if (points.size() >= 3) {
      if (points.back() != points.front()) {
        points.push_back((points.back() + points.front()) * 0.5);
        points.push_back(points.front());
      }
      TStroke *stroke = new TStroke(points);
      stroke->setSelfLoop(true);
      image->addStroke(stroke);
    }
    points.clear();
  };
  for (const Path::Element &element : path.elements) {
    const TThickPoint point(element.p.x, element.p.y, 0);
    if (element.op == Path::Op::Move) {
      finishContour();
      points.push_back(point);
    } else if (points.empty())
      continue;
    else if (element.op == Path::Op::Line) {
      points.push_back((points.back() + point) * 0.5);
      points.push_back(point);
    } else {
      std::vector<TThickQuadratic *> quadratics;
      computeQuadraticsFromCubic(
          points.back(), TThickPoint(element.c0.x, element.c0.y, 0),
          TThickPoint(element.c1.x, element.c1.y, 0), point, 0.09, quadratics);
      for (TThickQuadratic *quadratic : quadratics) {
        points.push_back(quadratic->getP1());
        points.push_back(quadratic->getP2());
        delete quadratic;
      }
    }
  }
  finishContour();
}

//---------------------------------------------------------

void paintOutlineRegion(TRegion *region, const std::vector<Path> &paths,
                        int styleId) {
  TPointD point;
  const bool filled =
      region->getInternalPoint(point) &&
      std::any_of(paths.begin(), paths.end(),
                  [&](const Path &path) { return path.contains(point); });
  region->setStyle(filled ? styleId : 0);
  for (UINT i = 0; i < region->getSubregionCount(); ++i)
    paintOutlineRegion(region->getSubregion(i), paths, styleId);
}

TVectorImageP vectorizeLayout(const TTextOutlines::Layout &layout, double scale,
                              int styleId) {
  TVectorImageP image = new TVectorImage;
  std::vector<Path> paths;
  for (const Path &path : layout.paths) {
    paths.push_back(path.transformed(TScale(scale)));
    addContours(image, paths.back());
  }
  for (UINT i = 0; i < image->getStrokeCount(); ++i)
    image->getStroke(i)->setStyle(styleId);
  if (image->getStrokeCount() > 1) image->group(0, image->getStrokeCount());
  image->enableRegionComputing(true, true);
  image->findRegions();
  for (UINT i = 0; i < image->getRegionCount(); ++i)
    paintOutlineRegion(image->getRegion(i), paths, styleId);
  return image;
}

//---------------------------------------------------------

//! \p picture (255: nothing) as ink.
TToonzImageP inkOf(const TRasterGR8P &picture, int styleId) {
  TRasterCM32P raster(picture ? picture->getLx() : 0,
                      picture ? picture->getLy() : 0);
  for (int y = 0; y < raster->getLy(); ++y) {
    const TPixelGR8 *source = picture->pixels(y);
    TPixelCM32 *pixel       = raster->pixels(y);
    for (int x = 0; x < raster->getLx(); ++x)
      pixel[x] = source[x].value == 255
                     ? TPixelCM32(0, 0, 255)
                     : TPixelCM32(styleId, 0, source[x].value);
  }
  return new TToonzImage(raster, raster->getBounds());
}

class UndoTypeTool final : public ToolUtils::TToolUndo {
  std::vector<TStroke *> m_strokes;
  std::vector<TFilledRegionInf> *m_fillInformationBefore,
      *m_fillInformationAfter;
  TVectorImageP m_image;

public:
  UndoTypeTool(std::vector<TFilledRegionInf> *fillInformationBefore,
               std::vector<TFilledRegionInf> *fillInformationAfter,
               TXshSimpleLevel *level, const TFrameId &frameId,
               bool isFrameCreated, bool isLevelCreated)
      : ToolUtils::TToolUndo(level, frameId, isFrameCreated, isLevelCreated)
      , m_fillInformationBefore(fillInformationBefore)
      , m_fillInformationAfter(fillInformationAfter) {}

  ~UndoTypeTool() {
    delete m_fillInformationBefore;
    delete m_fillInformationAfter;
    clearPointerContainer(m_strokes);
  }

  void addStroke(TStroke *stroke) {
    TStroke *s = new TStroke(*stroke);
    s->setId(stroke->getId());
    m_strokes.push_back(s);
  }

  void undo() const override {
    TTool::Application *application = TTool::getApplication();

    TVectorImageP image = m_level->getFrame(m_frameId, true);
    assert(!!image);
    if (!image) return;
    TThread::MutexLocker lock(image->getMutex());
    UINT i;
    for (i = 0; i < m_strokes.size(); i++) {
      VIStroke *stroke = image->getStrokeById(m_strokes[i]->getId());
      if (!stroke) return;
      image->deleteStroke(stroke);
    }

    if (m_fillInformationBefore) {
      UINT size = m_fillInformationBefore->size();
      TRegion *reg;
      for (i = 0; i < size; i++) {
        reg = image->getRegion((*m_fillInformationBefore)[i].m_regionId);
        assert(reg);
        if (reg) reg->setStyle((*m_fillInformationBefore)[i].m_styleId);
      }
    }
    removeLevelAndFrameIfNeeded();
    application->getCurrentXsheet()->notifyXsheetChanged();
    notifyImageChanged();
  }

  void redo() const override {
    insertLevelAndFrameIfNeeded();
    TVectorImageP image = m_level->getFrame(m_frameId, true);
    assert(!!image);
    if (!image) return;

    TTool::Application *application = TTool::getApplication();

    TThread::MutexLocker lock(image->getMutex());
    UINT i;
    for (i = 0; i < m_strokes.size(); i++) {
      TStroke *stroke = new TStroke(*m_strokes[i]);
      stroke->setId(m_strokes[i]->getId());
      image->addStroke(stroke);
    }

    if (image->isComputedRegionAlmostOnce()) image->findRegions();

    if (m_fillInformationAfter) {
      UINT size = m_fillInformationAfter->size();
      TRegion *reg;
      for (i = 0; i < size; i++) {
        reg = image->getRegion((*m_fillInformationAfter)[i].m_regionId);
        assert(reg);
        if (reg) reg->setStyle((*m_fillInformationAfter)[i].m_styleId);
      }
    }
    application->getCurrentXsheet()->notifyXsheetChanged();
    notifyImageChanged();
  }

  int getSize() const override {
    if (m_fillInformationAfter && m_fillInformationBefore)
      return sizeof(*this) +
             m_fillInformationBefore->capacity() * sizeof(TFilledRegionInf) +
             m_fillInformationAfter->capacity() * sizeof(TFilledRegionInf) +
             +m_strokes.capacity() * sizeof(TStroke) + 500;
    else
      return sizeof(*this) + m_strokes.capacity() * sizeof(TStroke) + 500;
  }

  std::wstring getToolName() override { return L"Type Tool"; }
};

//---------------------------------------------------------

class RasterUndoTypeTool final : public TRasterUndo {
  TTileSetCM32 *m_afterTiles;

public:
  RasterUndoTypeTool(TTileSetCM32 *beforeTiles, TTileSetCM32 *afterTiles,
                     TXshSimpleLevel *level, const TFrameId &id,
                     bool createdFrame, bool createdLevel)
      : TRasterUndo(beforeTiles, level, id, createdFrame, createdLevel, 0)
      , m_afterTiles(afterTiles) {}

  ~RasterUndoTypeTool() { delete m_afterTiles; }

  void redo() const override {
    insertLevelAndFrameIfNeeded();
    TToonzImageP image = getImage();
    if (!image) return;
    if (m_afterTiles) {
      ToonzImageUtils::paste(image, m_afterTiles);
      ToolUtils::updateSaveBox();
    }

    TTool::getApplication()->getCurrentXsheet()->notifyXsheetChanged();
    notifyImageChanged();
  }

  int getSize() const override {
    if (m_afterTiles)
      return TRasterUndo::getSize() + m_afterTiles->getMemorySize();
    else
      return TRasterUndo::getSize();
  }

  std::wstring getToolName() override { return L"Type Tool"; }
};

}  // namespace

//---------------------------------------------------------
//
// TypeTool
//
//---------------------------------------------------------

TypeTool typeTool;

TypeTool::TypeTool()
    : TTool("T_Type")
    , m_fontFamilyMenu("Font:")                  // W_ToolOptions_FontName
    , m_typeFaceMenu("Style:")                   // W_ToolOptions_TypeFace
    , m_vertical("Vertical Orientation", false)  // W_ToolOptions_Vertical
    , m_textHistoryEnabled("Text History", false)
    , m_size("Size:")     // W_ToolOptions_Size
    , m_dimension(1)      // to be set the m_size value on the first-click
    , m_validFonts(true)  // false)
    , m_initialized(false)
    , m_cursorId(ToolCursor::CURSOR_NO)
    , m_pixelSize(1)
    , m_cursorIndex(0)
    , m_preeditRange(0, 0)
    , m_textBox(TRectD(0, 0, 0, 0))
    , m_isVertical(false)
    , m_undo(0) {
  bind(TTool::VectorImage | TTool::ToonzImage | TTool::EmptyTarget);
  m_prop[0].bind(m_fontFamilyMenu);
  m_prop[1].bind(m_typeFaceMenu);
  m_prop[1].bind(m_size);
  m_prop[1].bind(m_vertical);
  m_prop[1].bind(m_textHistoryEnabled);
  m_vertical.setId("Orientation");
  m_textHistoryEnabled.setId("TextHistory");
  m_fontFamilyMenu.setId("TypeFont");
  m_typeFaceMenu.setId("TypeStyle");
  m_size.setId("TypeSize");
}

TypeTool::~TypeTool() {}

//---------------------------------------------------------

void TypeTool::updateTranslation() {
  m_fontFamilyMenu.setUINameW(
      uiText("TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Font:")));
  m_typeFaceMenu.setUINameW(
      uiText("TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Style:")));
  m_vertical.setUINameW(uiText(
      "TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Vertical Orientation")));
  m_textHistoryEnabled.setUINameW(
      uiText("TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Text History")));
  m_size.setUINameW(uiText("TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Size:")));
}

//---------------------------------------------------------

int TypeTool::getCursorId() const {
  if (m_viewer && m_viewer->getGuidedStrokePickerMode())
    return m_viewer->getGuidedStrokePickerCursor();
  return m_cursorId;
}

//---------------------------------------------------------

bool TypeTool::onPropertyChanged(std::string propertyName) {
  if (propertyName == m_textHistoryEnabled.getName()) {
    m_textHistory.load();
    const bool enabled = m_textHistoryEnabled.getValue();
    m_textHistory.setEnabled(enabled);
    if (enabled)
      showWindow();
    else if (m_window)
      m_window->hide();
    return true;
  }

  if (!m_validFonts) return false;

  if (propertyName == m_fontFamilyMenu.getName())
    setFont(m_fontFamilyMenu.getValue());
  else if (propertyName == m_typeFaceMenu.getName())
    setTypeface(m_typeFaceMenu.getValue());
  else if (propertyName == m_size.getName())
    setSize(m_size.getValue());
  else if (propertyName == m_vertical.getName())
    setVertical(m_vertical.getValue());
  else
    return false;
  syncTextHistoryFontSettings();
  return true;
}

//---------------------------------------------------------
//
// Fonts
//
//---------------------------------------------------------

void TypeTool::init() {
  if (m_initialized) return;
  loadFonts();
  if (!m_validFonts) return;  // looks again the next time
  m_initialized = true;

  m_textHistory.load();
  m_textHistoryEnabled.setValue(m_textHistory.isEnabled());

  for (const wchar_t *size :
       {L"36", L"58", L"70", L"86", L"100", L"150", L"200"})
    m_size.addValue(size);
  m_size.setValue(L"70");
}

//---------------------------------------------------------

void TypeTool::loadFonts() {
  std::vector<std::wstring> names;
  if (const TTextOutlines::Service *service = TTextOutlines::service())
    names = service->families();
  m_validFonts = !names.empty();
  if (!m_validFonts) return;

  for (const std::wstring &name : names) m_fontFamilyMenu.addValue(name);

  std::string favFontApp     = EnvCurrentFont;
  std::wstring favouriteFont = ::to_wstring(favFontApp);
  if (m_fontFamilyMenu.isValue(favouriteFont))
    m_fontFamilyMenu.setValue(favouriteFont);
  setFont(m_fontFamilyMenu.getValue());
}

//---------------------------------------------------------

void TypeTool::initTypeFaces() {
  std::wstring oldTypeface = m_typeFaceMenu.getValue();
  m_typeFaceMenu.deleteAllValues();
  if (const TTextOutlines::Service *service = TTextOutlines::service())
    for (const std::wstring &style : service->styles(m_fontFamily))
      m_typeFaceMenu.addValue(style);
  if (m_typeFaceMenu.isValue(oldTypeface)) m_typeFaceMenu.setValue(oldTypeface);

  TTool::getApplication()->getCurrentTool()->notifyToolComboBoxListChanged(
      m_typeFaceMenu.getName());
}

//---------------------------------------------------------

void TypeTool::makeFont() {
  const TTextOutlines::Service *service = TTextOutlines::service();
  if (!service) return;
  m_font    = service->font(m_fontFamily, m_typeface, (int)m_dimension);
  m_metrics = m_font->metrics();
}

//---------------------------------------------------------

void TypeTool::setFont(const std::wstring &family) {
  if (m_fontFamily == family) return;
  m_fontFamily             = family;
  std::wstring oldTypeface = m_typeFaceMenu.getValue();
  initTypeFaces();
  if (oldTypeface != m_typeFaceMenu.getValue()) {
    if (m_typeFaceMenu.isValue(L"Regular")) m_typeFaceMenu.setValue(L"Regular");
    m_typeface = m_typeFaceMenu.getValue();
  }
  makeFont();

  updateLetters();
  invalidate();
  EnvCurrentFont = ::to_string(m_fontFamily);
}

//---------------------------------------------------------

void TypeTool::setTypeface(const std::wstring &typeface) {
  if (m_typeface == typeface) return;
  m_typeface = typeface;
  makeFont();
  updateLetters();
  invalidate();
}

//---------------------------------------------------------

void TypeTool::setSize(const std::wstring &strSize) {
  // font e tool fields update
  double dimension = std::stod(strSize);

  TImageP img      = getImage(true);
  TToonzImageP ti  = img;
  TVectorImageP vi = img;
  // for vector levels, adjust size according to the ratio between
  // the viewer dpi and the vector level's dpi
  if (vi) dimension *= Stage::inch / Stage::standardDpi;

  if (m_dimension == dimension) return;

  assert(m_dimension != 0);
  double ratio = dimension / m_dimension;
  m_dimension  = dimension;
  makeFont();

  // text update

  if (m_string.empty()) return;

  for (Letter &letter : m_string) {
    if (TVectorImageP vi = letter.image) vi->transform(TScale(ratio));
    letter.advance *= ratio;
  }
  if (ti)
    updateLetters();
  else
    updateCharPositions();

  invalidate();
}

//---------------------------------------------------------

void TypeTool::setVertical(bool vertical) {
  if (vertical == m_isVertical) return;

  m_isVertical = vertical;
  updateCharPositions();
  invalidate();
}

//---------------------------------------------------------

TypeTool::FontSettings TypeTool::currentFontSettings() const {
  FontSettings font;
  font.family = m_fontFamilyMenu.getValue();
  font.style  = m_typeFaceMenu.getValue();
  font.size   = m_size.getValue();
  return font;
}

const TEnumProperty::Range &TypeTool::fontFamilies() const {
  return m_fontFamilyMenu.getRange();
}
const TEnumProperty::Range &TypeTool::fontStyles() const {
  return m_typeFaceMenu.getRange();
}
const TEnumProperty::Range &TypeTool::fontSizes() const {
  return m_size.getRange();
}

//---------------------------------------------------------

void TypeTool::applyFontSettings(const FontSettings &font) {
  bool changed = false;

  bool familyAvailable =
      font.family.empty() || m_fontFamilyMenu.isValue(font.family);
  if (!font.family.empty() && familyAvailable) {
    if (m_fontFamilyMenu.getValue() != font.family) {
      m_fontFamilyMenu.setValue(font.family);
      setFont(font.family);
      changed = true;
    }
  }

  if (familyAvailable && !font.style.empty() &&
      m_typeFaceMenu.isValue(font.style) &&
      m_typeFaceMenu.getValue() != font.style) {
    m_typeFaceMenu.setValue(font.style);
    setTypeface(font.style);
    changed = true;
  }

  if (const int size = fontSizeFrom(font.size)) {
    std::wstring sizeValue = std::to_wstring(size);
    if (!m_size.isValue(sizeValue)) {
      m_size.addValue(sizeValue);
      TTool::getApplication()->getCurrentTool()->notifyToolComboBoxListChanged(
          m_size.getName());
    }
    if (m_size.getValue() != sizeValue) {
      m_size.setValue(sizeValue);
      setSize(sizeValue);
      changed = true;
    }
  }

  if (changed) TTool::getApplication()->getCurrentTool()->notifyToolChanged();
}

//---------------------------------------------------------
//
// The history and its window
//
//---------------------------------------------------------

std::wstring TypeTool::currentText() const {
  std::wstring text;
  for (const Letter &letter : m_string)
    text += letter.isReturn() ? L'\n' : letter.key;
  return text;
}

//---------------------------------------------------------

void TypeTool::textHistoryEntryChanged() {
  m_formattedCacheValid = false;
  if (m_active) {
    updateCharPositions();
    invalidate();
  }
}

//---------------------------------------------------------

void TypeTool::setTextFromHistory(const std::wstring &sourceText) {
  if (!m_active || !m_validFonts || !getImage(false)) return;

  std::wstring text = normalizedText(sourceText);
  if (currentText() != text) {
    std::replace(text.begin(), text.end(), L'\n', L'\r');
    replaceText(text, 0, static_cast<int>(m_string.size()));
    m_cursorIndex  = static_cast<int>(m_string.size());
    m_preeditRange = std::make_pair(m_cursorIndex, m_cursorIndex);
  }
  textHistoryEntryChanged();
}

//---------------------------------------------------------

void TypeTool::syncTextHistoryDraft() {
  if (!m_textHistoryEnabled.getValue()) return;
  const std::wstring text = currentText();
  m_textHistory.setDraftSource(text);
  if (hasWindow())
    m_window->setText(text);
  else
    m_textHistory.saveDraft();
}

//---------------------------------------------------------

void TypeTool::syncTextHistoryFontSettings() {
  if (!m_textHistoryEnabled.getValue()) return;
  m_textHistory.setDraftFont(currentFontSettings());
  if (hasWindow())
    m_window->fontChanged();
  else
    m_textHistory.saveDraft();
  textHistoryEntryChanged();
}

//---------------------------------------------------------

void TypeTool::showWindow() {
  if (!m_textHistoryEnabled.getValue()) return;
  if (!m_window)
    m_window = TToolServices::instance()->makeTypeToolWindow(*this);
  if (m_window) m_window->show();
}

//---------------------------------------------------------
//
// A text with a format of its own
//
//---------------------------------------------------------

bool TypeTool::isFormattedText() const {
  return m_textHistoryEnabled.getValue() &&
         m_textHistory.draft().format == TypeToolTextFormat::Markdown;
}

//---------------------------------------------------------

bool TypeTool::updateFormattedText() {
  const TImageP target = getImage(false);
  if (!target) return false;
  const bool vectorTarget = !!TVectorImageP(target);
  const double scale      = vectorTarget ? Stage::inch / Stage::standardDpi : 1;
  TypeToolTextEntry entry = m_textHistory.draft();
  entry.source            = currentText();
  entry.font              = currentFontSettings();
  const int styleId       = getApplication()->getCurrentLevelStyleIndex();
  const bool cached =
      m_formattedCacheValid && sameTextEntry(entry, m_formattedEntry) &&
      m_formattedVertical == m_isVertical &&
      m_formattedIsVector == vectorTarget && m_formattedStyle == styleId;
  if (!cached) {
    m_formattedEntry      = entry;
    m_formattedVertical   = m_isVertical;
    m_formattedIsVector   = vectorTarget;
    m_formattedStyle      = styleId;
    m_formattedCacheValid = true;
    m_formattedVector     = TVectorImageP();
    m_formattedRaster     = TToonzImageP();
    m_formattedError.clear();
    m_formattedLayout = TTextOutlines::Layout();

    const TTextOutlines::Service *service = TTextOutlines::service();
    if (!service || !service->layOut(outlineDocument(entry, m_isVertical),
                                     m_formattedLayout)) {
      m_formattedError =
          uiText("TypeTool",
                 QT_TRANSLATE_NOOP("TypeTool",
                                   "Formatted Markdown is unavailable in this "
                                   "build."));
    } else if (!m_formattedLayout.paths.empty()) {
      if (vectorTarget) {
        m_formattedVector = vectorizeLayout(m_formattedLayout, scale, styleId);
      } else {
        TPoint position;
        const TRasterGR8P picture =
            service->picture(m_formattedLayout, position);
        if (!picture) {
          m_formattedError = uiText(
              "TypeTool",
              QT_TRANSLATE_NOOP(
                  "TypeTool",
                  "The formatted text is too large for a Toonz Raster image. "
                  "Reduce its size or use a vector level."));
        } else {
          m_formattedRaster       = inkOf(picture, styleId);
          m_formattedRasterOffset = convert(position);
        }
      }
    }
  }
  const TRectD box = m_formattedLayout.bounds;
  m_textBox =
      TRectD(m_startPoint.x + scale * box.x0, m_startPoint.y + scale * box.y0,
             m_startPoint.x + scale * box.x1, m_startPoint.y + scale * box.y1)
          .enlarge(cBorderSize * m_pixelSize);
  return m_formattedError.empty();
}

//---------------------------------------------------------

void TypeTool::drawFormattedText(TToolPainter &painter) {
  m_pixelSize = painter.pixelSize() * getViewer()->getDevPixRatio();
  if (!updateFormattedText()) return;
  const TImageP image = getImage(false);
  TPalette *palette   = image->getPalette();
  if (!palette) return;
  if (m_formattedVector) {
    const TVectorRenderData data(TTranslation(m_startPoint), TRect(), palette,
                                 0, false);
    painter.drawImage(data, m_formattedVector.getPointer());
  } else if (m_formattedRaster) {
    m_formattedRaster->setPalette(palette);
    const TDimension size = m_formattedRaster->getSize();
    const TTranslation position(m_startPoint + m_formattedRasterOffset +
                                TPointD(size.lx / 2, size.ly / 2));
    painter.drawRaster(position, m_formattedRaster);
  }
  ToolUtils::drawRect(painter, m_textBox, TPixel32::Black, 0x5555);
}

//---------------------------------------------------------

void TypeTool::addFormattedTextToToonzImage(const TToonzImageP &image) {
  const TRasterCM32P target = image->getRaster();
  const TRasterCM32P source = m_formattedRaster->getRaster();
  const TPointD position    = m_startPoint + m_formattedRasterOffset;
  const TRectD worldBounds(position.x, position.y, position.x + source->getLx(),
                           position.y + source->getLy());
  const TRect changedArea =
      ToonzImageUtils::convertWorldToRaster(worldBounds, image) *
      target->getBounds();
  if (changedArea.isEmpty()) return;
  TTileSetCM32 *before = new TTileSetCM32(target->getSize());
  before->add(target, changedArea);
  TRop::over(target, source,
             TTranslation(position + convert(target->getCenter())));
  TTileSetCM32 *after = new TTileSetCM32(target->getSize());
  after->add(target, changedArea);
  TXshSimpleLevel *level =
      getApplication()->getCurrentLevel()->getSimpleLevel();
  TUndoManager::manager()->add(
      new RasterUndoTypeTool(before, after, level, getCurrentFid(),
                             m_isFrameCreated, m_isLevelCreated));
  delete m_undo;
  m_undo = nullptr;
  ToolUtils::updateSaveBox();
}

//---------------------------------------------------------
//
// The letters
//
//---------------------------------------------------------

double TypeTool::advanceOf(const Letter &letter) const {
  return m_font && !letter.isReturn() ? m_font->advance(letter.key) : 0;
}

//---------------------------------------------------------

void TypeTool::setImage(Letter &letter, bool vector) const {
  if (letter.isReturn() || !m_font) return;
  if (vector) {
    TVectorImageP image = new TVectorImage;
    addContours(image, m_font->outline(letter.key));
    if (image->getStrokeCount() > 1) image->group(0, image->getStrokeCount());
    paintChar(image, letter.styleId);
    letter.image = image;
  } else
    letter.image = inkOf(m_font->picture(letter.key), letter.styleId);
  letter.advance = advanceOf(letter);
}

//---------------------------------------------------------

void TypeTool::updateLetters() {
  for (Letter &letter : m_string)
    setImage(letter, !!TVectorImageP(letter.image));
  updateCharPositions();
}

//---------------------------------------------------------

void TypeTool::updateCharPositions(int updateFrom) {
  if (isFormattedText()) {
    updateTextBox();
    return;
  }
  if (updateFrom < 0) updateFrom = 0;
  UINT size = m_string.size();
  TPointD currentOffset;
  const double height       = m_metrics.height;
  const double lineSpacing  = m_metrics.lineSpacing;
  const double vLineSpacing = m_metrics.averageCharWidth * 2.0;

  // Update from "updateFrom"
  if (updateFrom > 0) {
    if ((int)m_string.size() <= updateFrom - 1) return;
    const Letter &previous = m_string[updateFrom - 1];
    currentOffset          = previous.position - m_startPoint;
    if (m_isVertical) {
      if (previous.isReturn())
        currentOffset = TPointD(currentOffset.x - vLineSpacing, -height);
      else
        currentOffset = currentOffset + TPointD(0, -height);
    } else {
      if (previous.isReturn())
        currentOffset = TPointD(0, currentOffset.y - lineSpacing);
      else
        currentOffset = currentOffset + TPointD(previous.advance, 0);
    }
  }
  // Update whole characters
  else
    currentOffset = TPointD(0, m_isVertical ? -height : -m_metrics.descent);

  for (UINT j = updateFrom; j < size; j++) {
    m_string[j].position = m_startPoint + currentOffset;
    if (m_isVertical) {
      if (m_string[j].isReturn() || m_string[j].key == L' ')
        currentOffset = TPointD(currentOffset.x - vLineSpacing, -height);
      else
        currentOffset = currentOffset + TPointD(0, -height);
    } else {
      if (m_string[j].isReturn())
        currentOffset = TPointD(0, currentOffset.y - lineSpacing);
      else
        currentOffset = currentOffset + TPointD(m_string[j].advance, 0);
    }
  }

  // To be sure
  if (m_cursorIndex <= (int)m_string.size()) {
    updateCursorPoint();
    updateTextBox();
  }
}

//---------------------------------------------------------

void TypeTool::updateCursorPoint() {
  assert(0 <= m_cursorIndex && m_cursorIndex <= (int)m_string.size());
  const double descent = m_metrics.descent;

  if (m_string.empty())
    m_cursorPoint =
        m_isVertical ? m_startPoint : m_startPoint + TPointD(0, m_dimension);
  else if (m_cursorIndex == (int)m_string.size()) {
    const Letter &last = m_string.back();
    if (!m_isVertical) {
      if (last.isReturn())
        m_cursorPoint =
            TPointD(m_startPoint.x, last.position.y - m_metrics.lineSpacing +
                                        m_dimension + descent);
      else
        m_cursorPoint = last.position + TPointD(last.advance, 0) +
                        TPointD(0, m_dimension + descent);
    } else {
      if (last.isReturn())
        m_cursorPoint = TPointD(
            last.position.x - m_metrics.averageCharWidth * 2.0, m_startPoint.y);
      else
        m_cursorPoint = last.position;
    }
  } else
    m_cursorPoint =
        m_string[m_cursorIndex].position +
        TPointD(0, m_isVertical ? m_metrics.height : m_dimension + descent);
}

//---------------------------------------------------------

void TypeTool::updateTextBox() {
  if (isFormattedText() && m_active) {
    updateFormattedText();
    return;
  }
  UINT returnNumber        = 0;
  double currentLineLength = 0;
  double maxXLength        = 0;
  const double height      = m_metrics.height;

  for (const Letter &letter : m_string) {
    if (letter.isReturn()) {
      maxXLength        = std::max(maxXLength, currentLineLength);
      currentLineLength = 0;
      returnNumber++;
    } else
      currentLineLength += m_isVertical ? height : letter.advance;
  }
  maxXLength = std::max(maxXLength, currentLineLength);  // last line

  const double vLineSpacing = m_metrics.averageCharWidth * 2.0;
  if (m_isVertical)
    m_textBox = TRectD(m_startPoint.x - vLineSpacing * returnNumber,
                       m_startPoint.y - maxXLength,
                       m_startPoint.x + vLineSpacing, m_startPoint.y);
  else
    m_textBox = TRectD(m_startPoint.x,
                       m_startPoint.y - (m_metrics.lineSpacing * returnNumber +
                                         m_metrics.descent),
                       m_startPoint.x + maxXLength, m_startPoint.y + height);
  m_textBox = m_textBox.enlarge(cBorderSize * m_pixelSize);
}

//---------------------------------------------------------

void TypeTool::updateMouseCursor(const TPointD &pos) {
  if (!m_validFonts)
    m_cursorId = ToolCursor::CURSOR_NO;
  else if (m_textBox == TRectD(0, 0, 0, 0) || m_string.empty() ||
           !m_textBox.contains(pos))
    m_cursorId = ToolCursor::TypeOutCursor;
  else
    m_cursorId = ToolCursor::TypeInCursor;
}

//---------------------------------------------------------

void TypeTool::draw(TToolPainter &painter) {
  if (!m_active || !getImage(false)) return;
  if (isFormattedText()) {
    drawFormattedText(painter);
    return;
  }

  // draw text
  for (int j = 0; j < (int)m_string.size(); j++) {
    const Letter &letter = m_string[j];
    if (letter.isReturn()) continue;

    TImageP img        = getImage(false);
    TPalette *vPalette = img->getPalette();
    assert(vPalette);

    double charWidth = 0;
    if (TVectorImageP vi = letter.image) {
      TTranslation transl(TPointD(0, m_metrics.descent) + letter.position);
      const TVectorRenderData rd(transl, TRect(), vPalette, 0, false);
      painter.drawImage(rd, vi.getPointer());
      charWidth = vi->getBBox().getLx();
    } else if (TToonzImageP ti = letter.image) {
      TDimension dim = ti->getSize();
      ti->setPalette(vPalette);
      const TPoint rasterCenter(dim.lx / 2, dim.ly / 2);
      painter.drawRaster(
          TTranslation(letter.position) * TTranslation(convert(rasterCenter)),
          ti);
      charWidth = dim.lx;
    }

    // sottolineo i caratteri della preedit string
    if (m_preeditRange.first <= j && j < m_preeditRange.second) {
      painter.setColor(1, 0, 0);
      painter.drawSegment(letter.position,
                          letter.position + TPointD(charWidth, 0));
    }
  }

  // draw textbox
  double pixelSize = painter.pixelSize() * getViewer()->getDevPixRatio();
  if (!isAlmostZero(pixelSize - m_pixelSize)) {
    m_textBox   = m_textBox.enlarge((pixelSize - m_pixelSize) * cBorderSize);
    m_pixelSize = pixelSize;
  }
  ToolUtils::drawRect(painter, m_textBox, TPixel32::Black, 0x5555);

  // draw cursor
  painter.setColor(TPixel32::Black);
  painter.drawSegment(
      m_cursorPoint, m_cursorPoint + (m_isVertical ? TPointD(m_dimension, 0)
                                                   : TPointD(0, -m_dimension)));
}

//---------------------------------------------------------
//
// Placing the text
//
//---------------------------------------------------------

void TypeTool::stopEditing() {
  if (m_active == false) return;
  m_active              = false;
  m_formattedCacheValid = false;
  m_formattedVector     = TVectorImageP();
  m_formattedRaster     = TToonzImageP();
  m_string.clear();
  m_cursorIndex  = 0;
  m_textBox      = TRectD();
  m_preeditRange = std::make_pair(0, 0);
  invalidate();
  if (m_undo) {
    TUndoManager::manager()->add(m_undo);
    m_undo = 0;
  }
}

//---------------------------------------------------------

void TypeTool::addTextToVectorImage(const TVectorImageP &currentImage,
                                    std::vector<const TVectorImage *> &images) {
  UINT oldSize = currentImage->getStrokeCount();

  std::vector<TFilledRegionInf> *fillInformationBefore =
      new std::vector<TFilledRegionInf>;
  ImageUtils::getFillingInformationOverlappingArea(
      currentImage, *fillInformationBefore, m_textBox);

  currentImage->mergeImage(images);

  std::vector<TFilledRegionInf> *fillInformationAfter =
      new std::vector<TFilledRegionInf>;
  ImageUtils::getFillingInformationOverlappingArea(
      currentImage, *fillInformationAfter, m_textBox);

  UINT newSize = currentImage->getStrokeCount();

  TXshSimpleLevel *level =
      TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
  UndoTypeTool *undo =
      new UndoTypeTool(fillInformationBefore, fillInformationAfter, level,
                       getCurrentFid(), m_isFrameCreated, m_isLevelCreated);

  for (UINT j = oldSize; j < newSize; j++)
    undo->addStroke(currentImage->getStroke(j));
  TUndoManager::manager()->add(undo);
  if (m_undo) {
    delete m_undo;
    m_undo = 0;
  }
}

//---------------------------------------------------------

void TypeTool::addTextToToonzImage(const TToonzImageP &currentImage) {
  if (m_string.empty()) return;

  TRasterCM32P targetRaster = currentImage->getRaster();
  TRect changedArea;

  for (const Letter &letter : m_string)
    if (TToonzImageP ti = letter.image)
      changedArea += ToonzImageUtils::convertWorldToRaster(
          ti->getBBox() + letter.position, currentImage);

  if (!changedArea.isEmpty()) {
    TTileSetCM32 *beforeTiles = new TTileSetCM32(targetRaster->getSize());
    beforeTiles->add(targetRaster, changedArea);

    for (const Letter &letter : m_string)
      if (TToonzImageP srcTi = letter.image)
        TRop::over(
            targetRaster, srcTi->getRaster(),
            TTranslation(letter.position + convert(targetRaster->getCenter())));

    TTileSetCM32 *afterTiles = new TTileSetCM32(targetRaster->getSize());
    afterTiles->add(targetRaster, changedArea);

    TXshSimpleLevel *sl =
        TTool::getApplication()->getCurrentLevel()->getSimpleLevel();
    TFrameId id = getCurrentFid();

    TUndoManager::manager()->add(new RasterUndoTypeTool(
        beforeTiles, afterTiles, sl, id, m_isFrameCreated, m_isLevelCreated));
    if (m_undo) {
      delete m_undo;
      m_undo = 0;
    }

    ToolUtils::updateSaveBox();
  }
}

//---------------------------------------------------------

void TypeTool::addTextToImage() {
  if (!m_validFonts || m_string.empty()) return;
  const std::wstring committedText = currentText();

  TImageP img      = getImage(true);
  TVectorImageP vi = img;
  TToonzImageP ti  = img;

  if (!vi && !ti) return;

  if (isFormattedText()) {
    if (!updateFormattedText()) {
      TToolServices::instance()->warn(
          uiText("TypeTool", QT_TRANSLATE_NOOP("TypeTool", "Type Tool")),
          m_formattedError);
      return;
    }
    if (vi && m_formattedVector && m_formattedVector->getStrokeCount()) {
      TVectorImageP placed = m_formattedVector->cloneImage();
      placed->transform(TTranslation(m_startPoint));
      std::vector<const TVectorImage *> images(1, placed.getPointer());
      addTextToVectorImage(vi, images);
    } else if (ti && m_formattedRaster) {
      addFormattedTextToToonzImage(ti);
    }
  } else if (vi) {
    TThread::MutexLocker lock(vi->getMutex());
    std::vector<const TVectorImage *> images;
    for (const Letter &letter : m_string)
      if (TVectorImageP image = letter.image) {
        image->transform(
            TTranslation(TPointD(0, m_metrics.descent) + letter.position));
        images.push_back(image.getPointer());
      }
    addTextToVectorImage(vi, images);
  } else
    addTextToToonzImage(ti);

  notifyImageChanged();

  if (m_textHistoryEnabled.getValue()) {
    m_textHistory.setDraftFont(currentFontSettings());
    m_textHistory.addEntry(committedText);
    m_textHistory.setDraftSource(committedText);
    m_textHistory.saveDraft();
    if (hasWindow()) {
      m_window->setText(committedText);
      m_window->entriesChanged();
    }
  }

  m_string.clear();
  m_cursorIndex = 0;
  m_textBox     = TRectD();
}

//---------------------------------------------------------
//
// The mouse
//
//---------------------------------------------------------

void TypeTool::setCursorIndexFromPoint(const TPointD &point) {
  const int size = m_string.size();
  const int retNum =
      m_isVertical
          ? tround((m_startPoint.x - point.x) / m_dimension + 0.5)
          : tround((m_startPoint.y + m_dimension - point.y) / m_dimension -
                   0.5);

  int j = 0;
  for (int line = 0; line < retNum && j < size; j++)
    if (m_string[j].isReturn()) line++;

  double currentDispl = m_isVertical ? m_startPoint.y : m_startPoint.x;
  for (; j < size && !m_string[j].isReturn(); j++) {
    if (m_isVertical) {
      currentDispl -= m_dimension;
      if (currentDispl >= point.y) continue;
      if (fabs(currentDispl + m_dimension - point.y) >=
          fabs(currentDispl - point.y))
        ++j;
    } else {
      currentDispl += m_string[j].advance;
      if (currentDispl <= point.x) continue;
      if (fabs(currentDispl - m_string[j].advance - point.x) >=
          fabs(currentDispl - point.x))
        ++j;
    }
    break;
  }
  m_cursorIndex  = j;
  m_preeditRange = std::make_pair(m_cursorIndex, m_cursorIndex);
}

//---------------------------------------------------------

void TypeTool::mouseMove(const TPointD &pos, const TMouseEvent &) {
  updateMouseCursor(pos);
}

//---------------------------------------------------------

bool TypeTool::preLeftButtonDown() {
  if (getViewer() && getViewer()->getGuidedStrokePickerMode()) return false;

  if (m_validFonts && !m_active) touchImage();
  return true;
}

//---------------------------------------------------------

void TypeTool::leftButtonDown(const TPointD &pos, const TMouseEvent &) {
  TSelection::setCurrent(0);

  if (getViewer() && getViewer()->getGuidedStrokePickerMode()) {
    getViewer()->doPickGuideStroke(pos);
    return;
  }

  if (!m_validFonts) return;

  TImageP img      = getImage(true);
  TVectorImageP vi = img;
  TToonzImageP ti  = img;

  if (!vi && !ti) return;

  setSize(m_size.getValue());

  if (m_isFrameCreated) {
    if (vi)
      m_undo = new UndoTypeTool(
          0, 0, getApplication()->getCurrentLevel()->getSimpleLevel(),
          getCurrentFid(), m_isFrameCreated, m_isLevelCreated);
    else
      m_undo = new RasterUndoTypeTool(
          0, 0, getApplication()->getCurrentLevel()->getSimpleLevel(),
          getCurrentFid(), m_isFrameCreated, m_isLevelCreated);
  }

  m_active = true;

  if (!m_string.empty()) {
    if (m_textBox.contains(pos)) {
      if (isFormattedText()) {
        showWindow();
        return;
      }
      setCursorIndexFromPoint(pos);
      updateCursorPoint();
      invalidate();
      return;
    } else {
      resetInputMethod();
      addTextToImage();
    }
  }

  m_startPoint = pos;
  updateTextBox();
  updateCursorPoint();
  if (m_textHistoryEnabled.getValue()) {
    // Committing the previous block can deactivate editing via onImageChanged.
    m_active = true;
    showWindow();
    setTextFromHistory(m_textHistory.draft().source);
  }
  updateMouseCursor(pos);
  invalidate();
}

//---------------------------------------------------------

void TypeTool::rightButtonDown(const TPointD &pos, const TMouseEvent &) {
  if (!m_validFonts) return;

  if (!m_string.empty())
    addTextToImage();
  else
    stopEditing();
  m_cursorIndex = 0;
  updateMouseCursor(pos);
  invalidate();
}

//---------------------------------------------------------
//
// The keyboard
//
//---------------------------------------------------------

// cancella [from,to[ da m_string e lo rimpiazza con text
// n.b. NON fa updateCharPositions()
void TypeTool::replaceText(const std::wstring &text, int from, int to) {
  int stringLength = m_string.size();
  from             = tcrop(from, 0, stringLength);
  to               = tcrop(to, from, stringLength);

  TImageP img     = getImage(true);
  const bool vi   = !!TVectorImageP(img);
  const bool ti   = !!TToonzImageP(img);
  const int style = TTool::getApplication()->getCurrentLevelStyleIndex();

  std::vector<Letter> letters;
  for (wchar_t character : text) {
    Letter letter;
    letter.key = character;
    // A line break can come with a pasted text.
    if (!letter.isReturn()) {
      if (!vi && !ti) continue;
      letter.styleId = style;
      setImage(letter, vi);
    }
    letters.push_back(letter);
  }

  m_string.erase(m_string.begin() + from, m_string.begin() + to);
  m_string.insert(m_string.begin() + from, letters.begin(), letters.end());

  // setSize() only scales the advances: here the font's own again
  if (from > 0 && from < (int)m_string.size() &&
      !m_string[from - 1].isReturn() && !m_string[from].isReturn())
    m_string[from - 1].advance = advanceOf(m_string[from - 1]);
}

//---------------------------------------------------------

void TypeTool::addReturn() {
  Letter letter;
  letter.key = L'\r';
  m_string.insert(m_string.begin() + m_cursorIndex, letter);

  m_cursorIndex++;
  m_preeditRange = std::make_pair(m_cursorIndex, m_cursorIndex);
  updateCharPositions(m_cursorIndex - 1);
  invalidate();
}

//---------------------------------------------------------

void TypeTool::deleteKey() {
  if ((UINT)m_cursorIndex >= m_string.size()) return;
  m_string.erase(m_string.begin() + m_cursorIndex);

  if (m_cursorIndex > 0 && !m_string[m_cursorIndex - 1].isReturn())
    m_string[m_cursorIndex - 1].advance =
        advanceOf(m_string[m_cursorIndex - 1]);
  m_preeditRange = std::make_pair(m_cursorIndex, m_cursorIndex);
  updateCharPositions(m_cursorIndex);
  invalidate();
}

//---------------------------------------------------------

bool TypeTool::keyDown(const TKeyEvent &event) {
  const std::wstring &unicodeChar = event.text();
  if (event.isPaste() && unicodeChar.empty()) return true;

  // return if only ALT, SHIFT or CTRL key is pressed
  if (event.hasModifiers() && unicodeChar.empty()) return true;

  // per sicurezza
  m_preeditRange = std::make_pair(0, 0);

  if (!m_validFonts || !m_active) return true;

  bool textChanged = false;

  const auto moveTo = [this](int index) {
    if (index < 0 || index > (int)m_string.size()) return;
    m_cursorIndex  = index;
    m_preeditRange = std::make_pair(m_cursorIndex, m_cursorIndex);
  };
  const auto moveBy = [this](double dx, double dy) {
    setCursorIndexFromPoint(m_cursorPoint +
                            TPointD(dx * m_dimension, dy * m_dimension));
  };

  switch (event.key()) {
  case TKeyEvent::Key_Insert:
  case TKeyEvent::Key_CapsLock:
    return true;

  case TKeyEvent::Key_Home:
  case TKeyEvent::Key_PageUp:
    moveTo(0);
    updateCursorPoint();
    break;

  case TKeyEvent::Key_End:
  case TKeyEvent::Key_PageDown:
    moveTo((int)m_string.size());
    updateCursorPoint();
    break;

  case TKeyEvent::Key_Up:
    if (m_isVertical)
      moveTo(m_cursorIndex - 1);
    else
      moveBy(0, 0.5);
    updateCursorPoint();
    break;

  case TKeyEvent::Key_Down:
    if (m_isVertical)
      moveTo(m_cursorIndex + 1);
    else
      moveBy(0, -1.5);
    updateCursorPoint();
    break;

  case TKeyEvent::Key_Left:
    if (m_isVertical)
      moveBy(-0.5, 0);
    else
      moveTo(m_cursorIndex - 1);
    updateCursorPoint();
    break;

  case TKeyEvent::Key_Right:
    if (m_isVertical)
      moveBy(1.5, 0);
    else
      moveTo(m_cursorIndex + 1);
    updateCursorPoint();
    break;

  case TKeyEvent::Key_Escape:
    resetInputMethod();
    if (!m_string.empty())
      addTextToImage();
    else
      stopEditing();
    break;

  case TKeyEvent::Key_Delete:
    deleteKey();
    textChanged = true;
    break;

  case TKeyEvent::Key_Backspace:
    if (m_cursorIndex > 0) {
      m_cursorIndex--;
      deleteKey();
      textChanged = true;
    }
    break;

  case TKeyEvent::Key_Return:
  case TKeyEvent::Key_Enter:
    addReturn();
    textChanged = true;
    break;

  default:
    if (unicodeChar.empty()) return false;
    replaceText(unicodeChar, m_cursorIndex, m_cursorIndex);
    int startIndex = m_cursorIndex + 1;
    m_cursorIndex += unicodeChar.size();
    m_preeditRange = std::make_pair(startIndex, m_cursorIndex);
    updateCharPositions(startIndex - 1);
    textChanged = true;
  }

  if (textChanged) syncTextHistoryDraft();
  invalidate();
  return true;
}

//---------------------------------------------------------

void TypeTool::onInputText(const std::wstring &preedit,
                           const std::wstring &commit, int replacementStart,
                           int replacementLen) {
  // butto la vecchia preedit string
  m_preeditRange.first  = std::max(0, m_preeditRange.first);
  m_preeditRange.second = std::min((int)m_string.size(), m_preeditRange.second);
  if (m_preeditRange.first < m_preeditRange.second)
    m_string.erase(m_string.begin() + m_preeditRange.first,
                   m_string.begin() + m_preeditRange.second);

  // inserisco la commit string
  int stringLength = m_string.size();
  int a = tcrop(m_preeditRange.first + replacementStart, 0, stringLength);
  int b = tcrop(m_preeditRange.first + replacementStart + replacementLen, a,
                stringLength);
  replaceText(commit, a, b);
  int index = a + commit.length();

  // inserisco la nuova preedit string
  if (preedit.length() > 0) replaceText(preedit, index, index);
  m_preeditRange.first  = index;
  m_preeditRange.second = index + preedit.length();

  // aggiorno la posizione del cursore
  m_cursorIndex = m_preeditRange.second;
  updateCharPositions(a);
  syncTextHistoryDraft();
  invalidate();
}

//---------------------------------------------------------

void TypeTool::onActivate() {
  init();
  m_string.clear();
  m_textBox     = TRectD(0, 0, 0, 0);
  m_cursorIndex = 0;
  if (m_textHistoryEnabled.getValue()) showWindow();
}

//---------------------------------------------------------

void TypeTool::onDeactivate() {
  resetInputMethod();
  if (!m_string.empty())
    addTextToImage();  // call internally stopEditing()
  else
    stopEditing();
  if (m_window) m_window->hide();
}

//---------------------------------------------------------

void TypeTool::reset() {
  m_formattedCacheValid = false;
  m_formattedVector     = TVectorImageP();
  m_formattedRaster     = TToonzImageP();
  m_string.clear();
  m_textBox     = TRectD(0, 0, 0, 0);
  m_cursorIndex = 0;
}

//---------------------------------------------------------

void TypeTool::onImageChanged() { stopEditing(); }
