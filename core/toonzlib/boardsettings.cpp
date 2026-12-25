#include "trenderscale.h"
#include "toonz/boardsettings.h"

// TnzLib includes
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzfolders.h"
#include "toutputproperties.h"
#include "tsystem.h"
#include "tconvert.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>

namespace {
const std::map<BoardItem::Type, std::wstring> strs = {
    {BoardItem::FreeText, L"FreeText"},
    {BoardItem::ProjectName, L"ProjectName"},
    {BoardItem::SceneName, L"SceneName"},
    {BoardItem::Duration_Frame, L"Duration_Frame"},
    {BoardItem::Duration_SecFrame, L"Duration_SecFrame"},
    {BoardItem::Duration_HHMMSSFF, L"Duration_HHMMSSFF"},
    {BoardItem::CurrentDate, L"CurrentDate"},
    {BoardItem::CurrentDateTime, L"CurrentDateTime"},
    {BoardItem::UserName, L"UserName"},
    {BoardItem::ScenePath_Aliased, L"ScenePath_Aliased"},
    {BoardItem::ScenePath_Full, L"ScenePath_Full"},
    {BoardItem::MoviePath_Aliased, L"MoviePath_Aliased"},
    {BoardItem::MoviePath_Full, L"MoviePath_Full"},
    {BoardItem::Image, L"Image"}};

std::wstring type2String(BoardItem::Type type) {
  auto it = strs.find(type);
  return it == strs.end() ? L"" : it->second;
}
BoardItem::Type string2Type(std::wstring str) {
  for (const auto &kv : strs)
    if (kv.second == str) return kv.first;
  return BoardItem::TypeCount;
}

// The bytes a QString of the text was written as (TOStream's QString
// operator: its UTF-8)
std::string qstringBytes(const std::wstring &s) {
  return toUtf8AsQString(roundTripAsQString(s));
}

// What TIStream's QString operator read (tstream_qt.cpp): each byte of the
// string a character, a byte from 0x80 up the 16-bit value of the signed
// char (0xC3 became U+FFC3). Kept as it was.
std::wstring readAsQString(TIStream &is) {
  std::string s;
  is >> s;
  std::wstring w;
  w.reserve(s.size());
  for (char c : s) w += wchar_t((unsigned short)(short)(signed char)c);
  return w;
}

// QString::number(n).rightJustified(2, '0')
std::wstring twoDigits(int n) {
  std::wstring s = std::to_wstring(n);
  if (s.size() < 2) s.insert(0, 2 - s.size(), L'0');
  return s;
}

long long msecsNow() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}
};  // namespace

BoardItem::BoardItem() {
  m_name            = L"Item";
  m_type            = ProjectName;
  m_rect            = {0.1, 0.1, 0.8, 0.8};
  m_maximumFontSize = 300;
  m_color           = TPixel32(0, 0, 0, 255);
}

std::wstring BoardItem::getContentText(const TTextService::Service &service,
                                       ToonzScene *scene) {
  auto getDuration = [&]() {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int from, to, step;
    if (oprop->getRange(from, to, step))
      return to - from + 1;
    else
      return scene->getFrameCount();
  };

  switch (m_type) {
  case FreeText:
    return m_text;
    break;
  case ProjectName:
    return scene->getProject()->getName().getWideString();
    break;
  case SceneName:
    return scene->getSceneName();
    break;
  case Duration_Frame:
    return std::to_wstring(getDuration());
    break;
  case Duration_SecFrame: {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int fps                  = (int)oprop->getFrameRate();
    int frame                = getDuration();
    return std::to_wstring(frame / fps) + L" + " + std::to_wstring(frame % fps);
  } break;
  case Duration_HHMMSSFF: {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int fps                  = (int)oprop->getFrameRate();
    int frame                = getDuration();
    int hh                   = frame / (fps * 60 * 60);
    frame -= hh * fps * 60 * 60;
    int mm = frame / (fps * 60);
    frame -= mm * fps * 60;
    int ss = frame / fps;
    int ff = frame % fps;
    return twoDigits(hh) + L":" + twoDigits(mm) + L":" + twoDigits(ss) + L":" +
           twoDigits(ff);
  } break;
  case CurrentDate:
    // the system's locale, through the service (decision Q18-D)
    return service.formatDate(msecsNow(), false, "");
    break;
  case CurrentDateTime:
    return service.formatDate(msecsNow(), true, "");
    break;
  case UserName:
    return TSystem::getUserNameW();
    break;
  case ScenePath_Aliased:
    return scene->codeFilePath(scene->getScenePath()).getWideString();
    break;
  case ScenePath_Full:
    return scene->decodeFilePath(scene->getScenePath()).getWideString();
    break;
  case MoviePath_Aliased: {
    TFilePath fp = scene->getProperties()->getOutputProperties()->getPath();
    if (fp.getWideName() == L"")
      fp = fp.withName(scene->getScenePath().getName());
    return scene->codeFilePath(fp).getWideString();
  } break;
  case MoviePath_Full: {
    TFilePath fp = scene->getProperties()->getOutputProperties()->getPath();
    if (fp.getWideName() == L"")
      fp = fp.withName(scene->getScenePath().getName());
    return scene->decodeFilePath(fp).getWideString();
  } break;
  default:
    break;
  }
  return std::wstring();
}

TTextService::Rect BoardItem::getItemRect(TDimension imgSize) {
  const double w = imgSize.lx, h = imgSize.ly;
  return {w * m_rect.x, h * m_rect.y, w * m_rect.width, h * m_rect.height};
}

void BoardItem::drawItem(const TTextService::Service &service,
                         TTextService::Painter &p, TDimension imgSize,
                         int shrink, ToonzScene *scene) {
  using TTextService::Rect;
  Rect itemRect = getItemRect(imgSize);

  if (m_type == Image) {
    if (m_imgPath.isEmpty()) return;
    TFilePath decodedPath = scene->decodeFilePath(m_imgPath);
    std::unique_ptr<TTextService::Image> img = service.readImage(decodedPath);
    if (!img) return;
    if (m_imgARMode == KeepAspectRatio) {
      float ratio = std::min((float)itemRect.width / (float)img->width(),
                             (float)itemRect.height / (float)img->height());
      // QSizeF of floats, the top left a QPointF
      const double w = (float)img->width() * ratio,
                   h = (float)img->height() * ratio;
      const double x = itemRect.x + (itemRect.width - w) * 0.5f,
                   y = itemRect.y + (itemRect.height - h) * 0.5f;
      p.drawImage({x, y, w, h}, *img);
    } else if (m_imgARMode == IgnoreAspectRatio)
      p.drawImage(itemRect, *img);
    return;
  }

  std::wstring contentText = getContentText(service, scene);
  const int topLeft = TTextService::AlignLeft | TTextService::AlignTop;

  TTextService::Font tmpFont(m_font);
  tmpFont.pixelSize = 100;
  Rect tmpBounding  = service.boundingRect(tmpFont, itemRect, topLeft, contentText);

  float ratio = std::min(itemRect.width / tmpBounding.width,
                         itemRect.height / tmpBounding.height);

  // compute the font size which will just fit the item region
  int fontSize      = (int)(100.0f * ratio);
  tmpFont.pixelSize = fontSize;
  tmpBounding = service.boundingRect(tmpFont, itemRect, topLeft, contentText);
  bool isInRect;
  if (itemRect.width >= tmpBounding.width &&
      itemRect.height >= tmpBounding.height)
    isInRect = true;
  else
    isInRect = false;
  if (fontSize < m_maximumFontSize)
    while (1) {
      fontSize += (isInRect) ? 1 : -1;
      if (fontSize <= 0)  // cannot draw
        return;
      tmpFont.pixelSize = fontSize;
      tmpBounding =
          service.boundingRect(tmpFont, itemRect, topLeft, contentText);

      bool newIsInRect = (itemRect.width >= tmpBounding.width &&
                          itemRect.height >= tmpBounding.height);
      if (isInRect != newIsInRect) {
        if (isInRect) fontSize--;
        break;
      }
    }

  //----
  fontSize =
      std::min(fontSize, TRenderScale::pixels(m_maximumFontSize, shrink));

  TTextService::Font font(m_font);
  font.pixelSize = fontSize;

  p.setFont(font);
  p.setPen(m_color);

  if (m_type == FreeText)
    p.drawText(itemRect, topLeft, contentText);
  else
    p.drawText(itemRect, TTextService::AlignCenter, contentText);
}

void BoardItem::saveData(TOStream &os) {
  os.child("type") << type2String(m_type);
  os.child("name") << qstringBytes(m_name);
  os.child("rect") << m_rect.x << m_rect.y << m_rect.width << m_rect.height;

  if (m_type == Image) {
    // if the path is in library folder, then save the relative path
    TFilePath libFp = ToonzFolder::getLibraryFolder();
    if (libFp.isAncestorOf(m_imgPath))
      os.child("imgPath") << 1 << m_imgPath - libFp;
    else
      os.child("imgPath") << 0 << m_imgPath;
    os.child("imgARMode") << (int)m_imgARMode;
  } else {
    if (m_type == FreeText) os.child("text") << qstringBytes(m_text);

    os.child("maximumFontSize") << m_maximumFontSize;
    os.child("color") << (int)m_color.r << (int)m_color.g << (int)m_color.b
                      << (int)m_color.m;
    // a font that names no family: the default one's (QFont().family()),
    // none without a text service
    std::wstring family = m_font.family;
    if (!m_font.hasFamily) {
      TTextService::Service *service = TTextService::service();
      family = service ? service->defaultFontFamily() : std::wstring();
    }
    os.child("font") << qstringBytes(family) << (int)(m_font.bold ? 1 : 0)
                     << (int)(m_font.italic ? 1 : 0);
  }
}

void BoardItem::loadData(TIStream &is) {
  std::string tagName;
  while (is.matchTag(tagName)) {
    if (tagName == "type") {
      std::wstring typeStr;
      is >> typeStr;
      m_type = string2Type(typeStr);
    } else if (tagName == "name") {
      std::wstring str;
      is >> str;
      m_name = str;
    } else if (tagName == "rect") {
      double x, y, width, height;
      is >> x >> y >> width >> height;
      m_rect = {x, y, width, height};
    } else if (tagName == "imgPath") {
      int isInLibrary;
      TFilePath fp;
      is >> isInLibrary >> fp;
      if (isInLibrary == 1)
        m_imgPath = ToonzFolder::getLibraryFolder() + fp;
      else
        m_imgPath = fp;
    } else if (tagName == "imgARMode") {
      int mode;
      is >> mode;
      m_imgARMode = (AspectRatioMode)mode;
    } else if (tagName == "text") {
      std::wstring str;
      is >> str;
      m_text = str;
    } else if (tagName == "maximumFontSize") {
      is >> m_maximumFontSize;
    } else if (tagName == "color") {
      int r, g, b, a;
      is >> r >> g >> b >> a;
      m_color = TPixel32(r, g, b, a);
    } else if (tagName == "font") {
      int isBold, isItalic;
      std::wstring family = readAsQString(is);
      is >> isBold >> isItalic;
      setFontFamily(family);
      m_font.bold   = (isBold == 1);
      m_font.italic = (isItalic == 1);
    } else
      throw TException("unexpected tag: " + tagName);
    is.closeChild();
  }
}

//======================================================================================

BoardSettings::BoardSettings() : m_fileNameSuffix(L"board") {
  // add one item as an example
  m_items.emplace_back(new BoardItem());
}

BoardSettings::BoardSettings(const BoardSettings &other)
    : m_active(other.m_active)
    , m_duration(other.m_duration)
    , m_fileNameSuffix(other.m_fileNameSuffix) {
  for (const auto &item : other.m_items)
    m_items.emplace_back(new BoardItem(*item));
}

BoardSettings &BoardSettings::operator=(const BoardSettings &other) {
  if (this == &other) return *this;
  m_active         = other.m_active;
  m_duration       = other.m_duration;
  m_fileNameSuffix = other.m_fileNameSuffix;
  m_items.clear();
  for (const auto &item : other.m_items)
    m_items.emplace_back(new BoardItem(*item));
  return *this;
}

BoardSettings::~BoardSettings() {}

TRaster32P BoardSettings::getBoardRaster(TDimension &dim, int shrink,
                                         ToonzScene *scene) {
  TTextService::Service *service = TTextService::service();
  if (!service) return TRaster32P();

  // the board as a QImage (ARGB32, not premultiplied) held it, top row
  // first
  TRaster32P img(dim.lx, dim.ly);
  {
    std::unique_ptr<TTextService::Painter> painter =
        service->paintOn(img, false);
    if (painter) {
      painter->fillRect(0, 0, dim.lx, dim.ly, TPixel32(255, 255, 255, 255));

      // draw each item
      for (int i = getItemCount() - 1; i >= 0; i--)
        m_items[i]->drawItem(*service, *painter, dim, shrink, scene);
    }
  }

  // turned upside down, each pixel read as the QRgb (0xAARRGGBB) it is
  TRaster32P boardRas(dim);
  int img_y = dim.ly - 1;
  for (int j = 0; j < dim.ly; j++, img_y--) {
    TPixel32 *pix = boardRas->pixels(j);
    const std::uint32_t *img_p =
        reinterpret_cast<const std::uint32_t *>(img->pixels(img_y));
    for (int i = 0; i < dim.lx; i++, pix++, img_p++) {
      (*pix).r = (typename TPixel32::Channel)((*img_p >> 16) & 0xff);
      (*pix).g = (typename TPixel32::Channel)((*img_p >> 8) & 0xff);
      (*pix).b = (typename TPixel32::Channel)(*img_p & 0xff);
      (*pix).m = (typename TPixel32::Channel)(*img_p >> 24);
    }
  }
  return boardRas;
}

void BoardSettings::addNewItem(int insertAt) {
  // QList::insert: an index past the end appends
  insertAt = std::max(0, std::min(insertAt, getItemCount()));
  m_items.emplace(m_items.begin() + insertAt, new BoardItem());
}

void BoardSettings::removeItem(int index) {
  if (index < 0 || index >= getItemCount()) return;
  m_items.erase(m_items.begin() + index);
}

void BoardSettings::swapItems(int i, int j) {
  std::swap(m_items[i], m_items[j]);
}

void BoardSettings::saveData(TOStream &os, bool forPreset) {
  if (!forPreset) os.child("active") << (int)((m_active) ? 1 : 0);
  os.child("duration") << m_duration;
  os.child("fileNameSuffix") << qstringBytes(m_fileNameSuffix);
  if (!m_items.empty()) {
    os.openChild("boardItems");
    for (int i = 0; i < getItemCount(); i++) {
      os.openChild("item");
      m_items[i]->saveData(os);
      os.closeChild();
    }
    os.closeChild();
  }
}

void BoardSettings::loadData(TIStream &is) {
  std::string tagName;
  while (is.matchTag(tagName)) {
    if (tagName == "active") {
      int val;
      is >> val;
      setActive(val == 1);
    } else if (tagName == "duration") {
      is >> m_duration;
    } else if (tagName == "fileNameSuffix") {
      m_fileNameSuffix = readAsQString(is);
    } else if (tagName == "boardItems") {
      m_items.clear();
      while (is.matchTag(tagName)) {
        if (tagName == "item") {
          std::unique_ptr<BoardItem> item(new BoardItem());
          item->loadData(is);
          m_items.push_back(std::move(item));
        } else
          throw TException("unexpected tag: " + tagName);
        is.closeChild();
      }
    } else
      throw TException("unexpected tag: " + tagName);
    is.closeChild();
  }
}