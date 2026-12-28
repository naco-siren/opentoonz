#include "toonz/stageparts.h"

#include "tcanvasutil.h"
#include "tcolorstyles.h"
#include "timage.h"
#include "tpalette.h"
#include "toonz/stage.h"
#include "toonz/stageplayer.h"
#include "tvectorimage.h"

#include <algorithm>

using namespace Stage;

//=============================================================================
// PaletteLook

namespace {
// What a style would save, but not its colours, which are put aside
class StyleReader final : public TOutputStreamInterface {
public:
  PaletteLook::Style m_style;

  TOutputStreamInterface &operator<<(double x) override { return add(x); }
  TOutputStreamInterface &operator<<(int x) override { return add(x); }
  TOutputStreamInterface &operator<<(UCHAR x) override { return add(x); }
  TOutputStreamInterface &operator<<(USHORT x) override { return add(x); }
  TOutputStreamInterface &operator<<(std::string s) override {
    add(s.size());
    m_style.m_others = canvasHash(s.data(), s.size(), m_style.m_others);
    return *this;
  }
  TOutputStreamInterface &operator<<(const TRaster32P &ras) override {
    if (!ras) return add(0);
    add(ras->getLx()), add(ras->getLy());
    ras->lock();
    for (int y = 0; y < ras->getLy(); ++y)
      m_style.m_others = canvasHash(
          ras->pixels(y), ras->getLx() * sizeof(TPixel32), m_style.m_others);
    ras->unlock();
    return *this;
  }
  TOutputStreamInterface &operator<<(const TPixel32 &color) override {
    m_style.m_colors.push_back(color);
    return *this;
  }

private:
  template <class T>
  TOutputStreamInterface &add(T x) {
    m_style.m_others = canvasHash(&x, sizeof x, m_style.m_others);
    return *this;
  }
};
}  // namespace

PaletteLook::PaletteLook(const TPalette &palette) {
  m_styles.reserve(palette.getStyleCount());
  for (int i = 0; i < palette.getStyleCount(); ++i) {
    const TColorStyle *style = palette.getStyle(i);
    StyleReader reader;
    style->save(reader);
    reader << int(style->isEnabled());
    // (those it does not save)
    for (int j = 0; j < style->getColorParamCount(); ++j)
      reader << style->getColorParamValue(j);
    m_styles.push_back(std::move(reader.m_style));
  }
}

bool PaletteLook::isWhereWith(const PaletteLook &others) const {
  if (m_styles.size() != others.m_styles.size()) return false;
  for (std::size_t i = 0; i < m_styles.size(); ++i) {
    const Style &a = m_styles[i], &b = others.m_styles[i];
    if (a.m_others != b.m_others || a.m_colors.size() != b.m_colors.size())
      return false;
    for (std::size_t j = 0; j < a.m_colors.size(); ++j)
      if (b.m_colors[j].m > a.m_colors[j].m) return false;
  }
  return true;
}

//=============================================================================
// FramePart

namespace {
int tilesAcross(int length) {
  return (length + FramePart::c_tile - 1) / FramePart::c_tile;
}
}  // namespace

void FramePart::setPixels(const TRasterP &ras, const TRect &only) {
  const int nx = tilesAcross(ras->getLx()), ny = tilesAcross(ras->getLy());
  m_tiles.resize(nx * ny);
  if (only.isEmpty()) return;

  const int size = ras->getPixelSize();
  ras->lock();
  for (int ty = only.y0 / c_tile; ty <= only.y1 / c_tile; ++ty)
    for (int tx = only.x0 / c_tile; tx <= only.x1 / c_tile; ++tx) {
      const TRect tile = whereTile(ty * nx + tx);
      std::uint64_t h  = 0;
      for (int y = tile.y0; y <= tile.y1; ++y)
        h = canvasHash(ras->getRawData(tile.x0, y),
                       (std::size_t)tile.getLx() * size, h);
      m_tiles[ty * nx + tx] = h;
    }
  ras->unlock();
}

TRect FramePart::whereTile(int index) const {
  const int nx = tilesAcross(m_size.lx);
  const int x = index % nx * c_tile, y = index / nx * c_tile;
  return TRect(x, y, std::min(x + c_tile, m_size.lx) - 1,
               std::min(y + c_tile, m_size.ly) - 1);
}

TCanvasIRect FramePart::placed(const TRect &rect,
                               const TCanvasIRect &view) const {
  // a pixel drawn on takes the nearest one of the raster
  const TRectD box =
      (m_aff * TRectD(rect.x0 - 2, rect.y0 - 2, rect.x1 + 3, rect.y1 + 3))
          .enlarge(2) *
      TRectD(view.x0, view.y0, view.x1, view.y1);
  if (box.x0 >= box.x1 || box.y0 >= box.y1) return TCanvasIRect();
  return TCanvasIRect(tfloor(box.x0), tfloor(box.y0), tceil(box.x1),
                      tceil(box.y1));
}

TCanvasIRect FramePart::bounds(const TCanvasIRect &view) const {
  return m_kind == Pixels ? placed(TRect(m_size), view)
                          : TCanvasTrace::bounds(m_calls);
}

TCanvasIRect FramePart::difference(const FramePart &other,
                                   const TCanvasIRect &view) const {
  if (m_kind != other.m_kind)
    return uniteRects(bounds(view), other.bounds(view));
  if (m_kind == Drawn) {
    TCanvasIRect where = TCanvasTrace::difference(m_calls, other.m_calls);
    if (!isLate() && !other.isLate()) return where;
    // The calls do not tell of all the colours that are on screen
    const auto styleOf = [](const FramePart &part, std::size_t i) {
      return part.m_shownWith && i < part.m_shownWith->m_styles.size()
                 ? &part.m_shownWith->m_styles[i]
                 : nullptr;
    };
    for (const FramePart *part : {this, &other})
      for (const auto &style : part->m_styles) {
        const auto *a = styleOf(*this, style.first),
                   *b = styleOf(other, style.first);
        if (!a || !b || !(*a == *b)) where = uniteRects(where, style.second);
      }
    return intersectRects(where, view);
  }
  if (m_how != other.m_how || m_tiles.size() != other.m_tiles.size())
    return uniteRects(bounds(view), other.bounds(view));
  TCanvasIRect where;
  for (int i = 0; i < (int)m_tiles.size(); ++i)
    if (m_tiles[i] != other.m_tiles[i])
      where = uniteRects(where, placed(whereTile(i), view));
  return where;
}

//=============================================================================
// FrameParts

std::uint64_t FrameParts::key(const Player &player) {
  const TAffine &p = player.m_placement, &d = player.m_dpiAff;
  const double numbers[] = {
      p.a11, p.a12, p.a13, p.a21, p.a22, p.a23,      d.a11,
      d.a12, d.a13, d.a21, d.a22, d.a23, player.m_z, player.m_onionSkinOpacity};
  const int others[] = {player.m_opacity,        player.m_filterColor.r,
                        player.m_filterColor.g,  player.m_filterColor.b,
                        player.m_filterColor.m,  player.m_onionSkinDistance,
                        player.m_frame,          player.m_column,
                        player.m_isCurrentColumn};
  return canvasHash(others, sizeof others, canvasHash(numbers, sizeof numbers));
}

const FramePart *FrameParts::before(const Player &player,
                                    const TImage *image) const {
  if (!m_before || m_parts.size() >= m_before->m_parts.size()) return nullptr;
  const FramePart &part = m_before->m_parts[m_parts.size()];
  return image && part.m_image == image && part.m_player == key(player)
             ? &part
             : nullptr;
}

std::shared_ptr<const PaletteLook> FrameParts::lookOf(const TPalette &palette) {
  auto &look = m_looks[{&palette, palette.getFrame()}];
  if (!look) look = std::make_shared<PaletteLook>(palette);
  return look;
}

bool FrameParts::isWorkedOn(const Player &player) {
  return player.m_isCurrentColumn && !player.m_isInSubXsheet &&
         (player.m_onionSkinDistance == c_noOnionSkin ||
          player.m_onionSkinDistance == 0);
}

bool FrameParts::takeOver(const Player &player, const TImage *image) {
  if (image == m_image) return false;
  if (m_palette && image && image->getPalette() == m_palette) return false;
  const FramePart *part = before(player, image);
  if (part) m_parts.push_back(*part);
  return part;
}
