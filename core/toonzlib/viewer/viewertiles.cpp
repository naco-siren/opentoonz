#include "toonz/viewer/viewertiles.h"

#include "viewerparts.h"

#include "toonz/stageparts.h"
#include "toonz/stageplayer.h"
#include "toonz/frozenframe.h"
#include "toonz/withoutopengl.h"
#include "tparallel.h"
#include "trop.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#ifdef __APPLE__
#include <pthread.h>
#endif

using namespace ViewerParts;

namespace {

const int kSize              = ViewerPicture::Tiles::c_size;
const std::size_t kTileBytes = std::size_t(kSize) * kSize * sizeof(TPixel32);
// Tiles around those in view, and pixels around those that are looked after
// (so that they need not be others at each step of a pan)
const int kAround = 1, kMargin = 2 * kSize;
// A change of more than this part of the view is not drawn at once, nor one
// that takes so many calls: in a spot of 80 pixels where a hundred layers are
// on top of each other they take 25 ms. (But what a tool works on is, for it
// follows the pointer, and what is below it is kept.)
const int kLarge = 16;  // a sixteenth
const int kMany  = 48;  // about 4 ms
// The overview: its scale, how far it goes beyond the view, in views (less if
// that takes more than this part of the tiles there may be)
const double kOverviewScale = 0.25, kOverviewReach = 1;
const int kOverviewPart = 6;  // a sixth

double area(const TCanvasIRect &r) {
  return r.isEmpty() ? 0 : double(r.width()) * r.height();
}

bool contains(const TCanvasIRect &a, const TCanvasIRect &b) {
  return a.x0 <= b.x0 && a.y0 <= b.y0 && a.x1 >= b.x1 && a.y1 >= b.y1;
}

int tileOf(int pixel) {
  return pixel >= 0 ? pixel / kSize : -((-pixel + kSize - 1) / kSize);
}

// Tiles, by where they are: x, y
typedef std::pair<int, int> At;

TCanvasIRect rectOf(const At &at) {
  const int x = at.first * kSize, y = at.second * kSize;
  return TCanvasIRect(x, y, x + kSize, y + kSize);
}

// Those that touch a rectangle, and so many around them
std::vector<At> tilesIn(const TCanvasIRect &r, int around = 0) {
  std::vector<At> all;
  if (r.isEmpty()) return all;
  for (int y = tileOf(r.y0) - around; y <= tileOf(r.y1 - 1) + around; ++y)
    for (int x = tileOf(r.x0) - around; x <= tileOf(r.x1 - 1) + around; ++x)
      all.push_back(At(x, y));
  return all;
}

//-----------------------------------------------------------------------------

// All it takes to draw a tile of the picture, and nothing of the scene's
// unless frame.isShared()
struct Picture {
  TPixel32 background;
  TPointD origin;
  std::vector<TCanvasSplitter::Piece> under, over;
  Stage::FrozenFrame frame;

  Picture(const TCanvasIRect &area, const TPointD &origin,
          Stage::RasterCopies *copies, const Stage::FrameParts *parts)
      : origin(origin), frame(area, origin, copies, parts) {}
};

struct Scratch {
  TRaster32P tile;
  Stage::FrozenFrame::Scratch layers;
};

typedef std::shared_ptr<Stage::FrozenFrame::Below> BelowP;

// As ViewerPicture::draw() on a raster of that size, in \p only
void drawTile(const Picture &picture, const At &at, const TRect &only,
              Scratch &scratch, const BelowP &below = BelowP()) {
  if (!scratch.tile) scratch.tile = TRaster32P(kSize, kSize);
  const TRaster32P &ras = scratch.tile;
  const TPoint corner(at.first * kSize, at.second * kSize);
  TRaster32P(ras->extract(only.x0, only.y0, only.x1, only.y1))
      ->fill(picture.background);
  const TPointD origin = picture.origin - convert(corner);
  Stage::drawPieces(picture.under, ras, origin, only);
  picture.frame.draw(ras, corner, only, scratch.layers, below.get());
  Stage::drawPieces(picture.over, ras, origin, only);
}

const TRect kWhole(0, 0, kSize - 1, kSize - 1);

//-----------------------------------------------------------------------------

// Gives the current drawing its regions, as drawing it does: that rounds its
// strokes, and so it is not to wait until there is time to draw.
class Regions final : public Stage::Visitor {
public:
  Regions() : Visitor(ImagePainter::VisualSettings()) {}
  void onImage(const Stage::Player &player) override {
    if (player.m_isPlaying || !player.m_isCurrentColumn) return;
    if (const TVectorImageP vi = player.image()) vi->recomputeRegionsIfNeeded();
  }
  void onRasterImage(TRasterImage *, const Stage::Player &) override {}
  void enableMask() override {}
  void disableMask() override {}
  void beginMask() override {}
  void endMask() override {}
};

struct Tile {
  const int id;
  const At at;
  // the others' lock
  enum State { Waiting, Drawing, Ready } state = Waiting;
  // for the main thread only
  bool isMade    = false;  // in the store
  bool isDropped = false;  // in no grid: to be let go of when it is made
  TCanvasIRect stale;      // changed since what it is drawn of

  Tile(int id, const At &at) : id(id), at(at) {}
};
typedef std::shared_ptr<Tile> TileP;

struct Task {
  TileP tile;
  std::shared_ptr<const Picture> picture;
  BelowP below;             // or null
  double rank     = 0;      // the lowest first
  bool isOverview = false;  // after all others, and not by all threads
};

// The threads that draw tiles. What they have done with stays here until the
// main thread takes it: only that one lets go of a picture.
class Workers {
  ViewerPicture::TileStore &m_store;
  std::function<void()> m_isReady;
  std::mutex m_mutex;
  std::condition_variable m_isWork, m_isDone;
  std::vector<Task> m_waiting, m_done;
  int m_drawing = 0, m_drawingOverview = 0;
  bool m_isOver = false;
  std::vector<std::thread> m_threads;

  void run() {
#ifdef __APPLE__
    // someone looks at the screen and waits
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
#endif
    TParallel::workAlone();
    Scratch scratch;
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
      auto next = m_waiting.end();
      m_isWork.wait(lock, [&] {
        next = std::min_element(m_waiting.begin(), m_waiting.end(),
                                [](const Task &a, const Task &b) {
                                  return std::make_pair(a.isOverview, a.rank) <
                                         std::make_pair(b.isOverview, b.rank);
                                });
        // (some are to be free when there is something else to draw)
        return m_isOver || (next != m_waiting.end() &&
                            (!next->isOverview ||
                             m_drawingOverview < (threadCount() + 1) / 2));
      });
      if (m_isOver) return;
      Task task = std::move(*next);
      m_waiting.erase(next);
      task.tile->state = Tile::Drawing;
      const bool isOverview = task.isOverview;
      ++m_drawing;
      m_drawingOverview += isOverview;
      lock.unlock();
      drawTile(*task.picture, task.tile->at, kWhole, scratch, task.below);
      m_store.make(task.tile->id, scratch.tile);
      lock.lock();
      task.tile->state = Tile::Ready;
      m_done.push_back(std::move(task));
      --m_drawing;
      m_drawingOverview -= isOverview;
      m_isDone.notify_all();
      if (m_isOver) return;
      if (isOverview) {
        m_isWork.notify_all();  // another one of these may be drawn
        continue;
      }
      lock.unlock();
      if (m_isReady) m_isReady();
      lock.lock();
    }
  }

public:
  Workers(ViewerPicture::TileStore &store, std::function<void()> isReady)
      : m_store(store), m_isReady(std::move(isReady)) {}
  ~Workers() {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_isOver = true;
      m_isWork.notify_all();
    }
    for (std::thread &thread : m_threads) thread.join();
  }

  int threadCount() const { return std::max(1, TParallel::threadCount() - 1); }

  void add(std::vector<Task> &&tasks) {
    if (tasks.empty()) return;
    while ((int)m_threads.size() < threadCount())
      m_threads.emplace_back([this] { run(); });
    std::lock_guard<std::mutex> lock(m_mutex);
    std::move(tasks.begin(), tasks.end(), std::back_inserter(m_waiting));
    m_isWork.notify_all();
  }

  // Not to be drawn any more. False: it has been begun.
  bool cancel(const TileP &tile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = std::find_if(m_waiting.begin(), m_waiting.end(),
                                 [&](const Task &t) { return t.tile == tile; });
    if (it == m_waiting.end()) return false;
    m_waiting.erase(it);
    return true;
  }

  std::vector<Task> takeDone() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::move(m_done);
  }
  bool isBegun(const TileP &tile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return tile->state != Tile::Waiting;
  }
  // Until one is done; false if there is none to wait for.
  bool wait() {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_isDone.wait(lock, [&] {
      return !m_done.empty() || (m_waiting.empty() && m_drawing == 0);
    });
    return !m_done.empty();
  }
  // Nothing waits any more and nobody draws.
  void stop() {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_waiting.clear();
    m_isDone.wait(lock, [&] { return m_drawing == 0; });
  }
};

//-----------------------------------------------------------------------------

// Tiles of one scale and angle
struct Grid {
  // Pixels are counted as in the view it was made for, from its bottom left
  // corner, however far that has been moved since.
  TAffine view;
  TPointD origin;
  std::map<At, TileP> tiles;

  // What it is of, in the pixels \p area; the tiles are inside of that
  const ToonzScene *scene = nullptr;
  TPixel32 background;
  bool meshes = true;
  TCanvasIRect area;
  TCanvasTrace::Calls under, over;
  Stage::FrameParts parts;
  // For the tiles to come, until something changes
  std::shared_ptr<const Picture> picture;

  // Another one has been begun since: the scene may have changed
  bool isOld = false;

  bool isOverview = false;

  // The view it was last shown in, where it stays when it is held
  TAffine shownView;
  TDimension shownSize;

  // How far the view has been moved since: false if it is another.
  bool isMoved(const TAffine &now, const TDimension &size, TPoint &by) const {
    if (now.a11 != view.a11 || now.a12 != view.a12 || now.a21 != view.a21 ||
        now.a22 != view.a22)
      return false;
    const TPointD d(0.5 * size.lx - origin.x + now.a13 - view.a13,
                    0.5 * size.ly - origin.y + now.a23 - view.a23);
    by = TPoint(tround(d.x), tround(d.y));
    return std::fabs(d.x - by.x) < 1e-6 && std::fabs(d.y - by.y) < 1e-6 &&
           std::fabs(d.x) < 1e8 && std::fabs(d.y) < 1e8;
  }
};

}  // namespace

//=============================================================================

struct ViewerPicture::Tiles::Imp {
  TileStore &m_store;
  std::unique_ptr<Workers> m_workers;
  int m_lastId = 0;

  // What draw() was last called with
  TDimension m_size;
  ToonzScene *m_scene = nullptr;
  int m_row           = 0;
  Options m_options;
  bool m_isMoving = false;

  std::unique_ptr<Grid> m_grid;  // the one that is shown
  std::unique_ptr<Grid> m_next;  // to be shown when what is in view is there
  bool m_isOneByOne = false;     // m_next's are shown as they come
  bool m_isHeld     = false;     // m_grid is shown as it was until then
  bool m_isAgain    = false;     // the scene has changed since m_next

  // Under them (doIdleWork()). Its pixels stay where they are in the
  // scene, however the view is moved.
  std::unique_ptr<Grid> m_overview;
  double m_overviewReach    = 0;      // what there was room for
  bool m_isOverviewOld      = false;  // the scene may have changed since
  bool m_isOverviewHidden   = false;  // it has: not to be shown
  bool m_isOverviewTooLarge = false;  // there is no room for the copies

  // While one part of the frame changes again and again: the tiles with what
  // is below it. They are of m_belowGrid's pixels.
  int m_lastPart = -1;  // the lowest one that changed the last time
  int m_part     = -1;  // the one they are below, or -1: there are none
  std::map<At, BelowP> m_below;
  TAffine m_belowView;
  TPointD m_belowOrigin;

  Gesture m_gesture = Gesture::Sharpen;
  TPointD m_pointer;
  bool m_hasPointer = false;
  std::vector<Place> m_places;
  std::vector<int> m_slowColumns;
  Stage::RasterCopies m_copies;
  std::vector<Scratch> m_scratch;  // for what is drawn at once

  std::size_t m_tileLimit = std::size_t(288) << 20;

  Imp(TileStore &store, std::function<void()> isReady)
      : m_store(store), m_workers(new Workers(store, std::move(isReady))) {
    m_copies.setLimit(std::size_t(200) << 20);
  }
  ~Imp() { clear(); }

  // A tile is in the store, or in nobody's hands
  void letGo(const TileP &tile) {
    if (tile->isMade)
      m_store.drop(tile->id);
    else if (!m_workers->cancel(tile))
      tile->isDropped = true;  // collect() does
  }
  // All of a grid but what another one has too
  void letGo(std::unique_ptr<Grid> &grid, const Grid *other) {
    if (!grid) return;
    for (const auto &t : grid->tiles) {
      const auto same = other ? other->tiles.find(t.first) : t_end();
      if (!other || same == other->tiles.end() || same->second != t.second)
        letGo(t.second);
    }
    grid.reset();
  }
  static std::map<At, TileP>::const_iterator t_end() {
    static const std::map<At, TileP> none;
    return none.end();
  }

  void clear() {
    m_workers->stop();
    letGo(m_next, m_grid.get());
    letGo(m_grid, nullptr);
    letGo(m_overview, nullptr);
    collect();
    m_copies.clear();
    forgetBelow();
    m_scratch.clear();
    m_places.clear();
    m_isAgain = false;
  }

  void collect() {
    for (const Task &task : m_workers->takeDone()) {
      task.tile->isMade = true;
      if (task.tile->isDropped) m_store.drop(task.tile->id);
    }
  }

  std::set<const Tile *> allTiles() const {
    std::set<const Tile *> all;
    for (const Grid *grid : {m_grid.get(), m_next.get(), m_overview.get()})
      if (grid)
        for (const auto &t : grid->tiles) all.insert(t.second.get());
    return all;
  }

  // The pixels of a grid that are in view
  TCanvasIRect seen(const Grid &grid) const {
    TPoint by;
    if (!grid.isMoved(m_options.view, m_size, by) &&
        !grid.isMoved(grid.shownView, grid.shownSize, by))
      return TCanvasIRect();
    return TCanvasIRect(-by.x, -by.y, m_size.lx - by.x, m_size.ly - by.y);
  }
  bool isThere(const Grid &grid) const {
    for (const At &at : tilesIn(seen(grid))) {
      const auto it = grid.tiles.find(at);
      if (it == grid.tiles.end() || !it->second->isMade) return false;
    }
    return true;
  }

  // The scene

  Options optionsOf(const Grid &grid) const {
    Options options = m_options;
    options.view    = grid.view;
    if (grid.isOverview)  // lines and letters would be four times as large
      options.camera = options.safeAreas = options.fieldGuide = false;
    return options;
  }
  template <class SetUp>
  void visit(const Grid &grid, const TCanvasIRect &area, SetUp setUp) {
    const Options options = optionsOf(grid);
    const TDimension size(area.width(), area.height());
    Stage::RasterPainter painter(size, options.view, TRect(size),
                                 visualSettings(options), false);
    static const TRaster32P nothing(1, 1);  // it is on the CPU that it draws
    painter.setTarget(nothing);
    painter.setDrawWhatItCan(true);
    painter.setTextures(&m_copies, grid.isOverview);
    painter.setOrigin(grid.origin);
    painter.setArea(area);
    setUp(painter);
    visitFrame(painter, m_scene, m_row, options);
    painter.flushRasterImages();
    if (painter.missing()) WithoutOpenGl::report(painter.missing());
  }

  // What a grid is of, to be compared with later
  void note(Grid &grid, const TCanvasIRect &area, Stage::FrameParts &&parts) {
    visit(grid, area,
          [&](Stage::RasterPainter &painter) { painter.setParts(&parts); });
    const Options options = optionsOf(grid);
    const Surroundings around(grid.origin, m_scene, m_row, options);
    TCanvasTrace under(area), over(area);
    around.drawUnder(under);
    around.drawOver(over);
    parts.m_before  = nullptr;
    grid.parts      = std::move(parts);
    grid.under      = under.takeCalls();
    grid.over       = over.takeCalls();
    grid.area       = area;
    grid.scene      = m_scene;
    grid.background = m_options.background;
    grid.meshes     = m_options.meshes;
  }

  // Notes it again, and says where it is different.
  TCanvasIRect look(Grid &grid, What what, const Changes &changes) {
    const bool isSame = grid.scene == m_scene &&
                        grid.background == m_options.background &&
                        grid.meshes == m_options.meshes;
    Stage::FrameParts parts;
    if (isSame && what == Some && (changes.image || changes.palette)) {
      parts.m_before  = &grid.parts;
      parts.m_image   = changes.image;
      parts.m_palette = changes.palette;
      if (!changes.where.isEmpty()) {
        const TRectD where =
            (TTranslation(grid.origin) * grid.view * changes.where).enlarge(3) *
            TRectD(grid.area.x0, grid.area.y0, grid.area.x1, grid.area.y1);
        if (where.x0 < where.x1 && where.y0 < where.y1)
          parts.m_where = intersectRects(
              TCanvasIRect(tfloor(where.x0), tfloor(where.y0),
                           tceil(where.x1) + 1, tceil(where.y1) + 1),
              grid.area);
        // nowhere in sight: any one pixel, for empty would be everywhere
        if (parts.m_where.isEmpty())
          parts.m_where = TCanvasIRect(grid.area.x0, grid.area.y0,
                                       grid.area.x0 + 1, grid.area.y0 + 1);
      }
    }
    Grid before;
    std::swap(before.under, grid.under);
    std::swap(before.over, grid.over);
    std::swap(before.parts, grid.parts);
    if (parts.m_before) parts.m_before = &before.parts;
    note(grid, grid.area, std::move(parts));

    const auto &now = grid.parts.m_parts, &then = before.parts.m_parts;
    bool isLike = isSame && now.size() == then.size();
    for (std::size_t i = 0; isLike && i < now.size(); ++i)
      isLike = now[i].m_kind == then[i].m_kind;
    if (!isLike) {
      if (!grid.isOverview) forgetBelow();
      return grid.area;
    }
    TCanvasIRect changed =
        uniteRects(TCanvasTrace::difference(before.under, grid.under),
                   TCanvasTrace::difference(before.over, grid.over));
    int lowest = -1;
    for (std::size_t i = 0; i < now.size(); ++i) {
      const TCanvasIRect where = now[i].difference(then[i], grid.area);
      if (lowest < 0 && !where.isEmpty()) lowest = int(i);
      changed = uniteRects(changed, where);
    }
    if (!grid.isOverview && lowest >= 0) partChanges(grid, lowest);
    return intersectRects(changed, grid.area);
  }

  // What is below the part that changes

  void forgetBelow() {
    m_below.clear();
    m_part = m_lastPart = -1;
  }
  void partChanges(const Grid &grid, int part) {
    const bool isAgain = part == m_lastPart;
    // (what is out of the area may have changed too, but then the area is
    // another one first, and with it the tiles are looked at)
    if (m_part >= 0 &&
        (part < m_part || (part > m_part && isAgain) || !isBelowOf(grid)))
      m_below.clear(), m_part = -1;
    if (m_part < 0 && isAgain && part > 0) {
      m_part        = part;
      m_belowView   = grid.view;
      m_belowOrigin = grid.origin;
    }
    m_lastPart = part;
  }
  bool isBelowOf(const Grid &grid) const {
    return m_belowView == grid.view && m_belowOrigin == grid.origin;
  }
  // The one for a tile of the picture, if there are any and there is room
  BelowP belowOf(const Grid &grid, const Picture &picture, const At &at,
                 bool isNew) {
    if (m_part < 0 || grid.isOverview || !isBelowOf(grid)) return nullptr;
    const auto it = m_below.find(at);
    if (it != m_below.end()) return it->second;
    if (!isNew) return nullptr;
    const TDimension size(kSize, kSize);
    const bool isTwo = picture.frame.isInGroup(m_part);
    // no more than half of what there is: the copies go first
    if ((m_below.size() + 1) * (isTwo ? 2 : 1) * kTileBytes >
        m_copies.limit() / 2)
      return nullptr;
    const auto frame = m_copies.room(size);
    const auto group = isTwo ? m_copies.room(size) : nullptr;
    if (!frame || (isTwo && !group)) return nullptr;
    return m_below[at] = std::make_shared<Stage::FrozenFrame::Below>(
               m_part, frame, group);
  }

  std::shared_ptr<Picture> record(const Grid &grid, const TCanvasIRect &area,
                                  bool isCopied) {
    const auto picture = std::make_shared<Picture>(
        area, grid.origin, isCopied ? &m_copies : nullptr, &grid.parts);
    // (the overview's copies are added to those of the view, which stay)
    if (isCopied && !grid.isOverview) m_copies.begin();
    visit(grid, area, [&](Stage::RasterPainter &painter) {
      painter.setFrozen(&picture->frame);
    });
    if (isCopied && !grid.isOverview) m_copies.end();
    const Options options = optionsOf(grid);
    const Surroundings around(TPointD(), m_scene, m_row, options);
    const TCanvasIRect recorded =
        Stage::FrozenFrame::recorded(area, grid.origin);
    TCanvasSplitter under(recorded), over(recorded);
    around.drawUnder(under);
    around.drawOver(over);
    picture->under      = under.takePieces();
    picture->over       = over.takePieces();
    picture->background = m_options.background;
    return picture;
  }

  // Tiles

  // Draws them, or parts of them, before it returns.
  void drawNow(const Grid &grid, const Picture &picture,
               const std::vector<std::pair<TileP, TRect>> &parts) {
    if (parts.empty()) return;
    const int count = (int)parts.size();
    if ((int)m_scratch.size() < count)
      m_scratch.resize(std::min(count, 2 * TParallel::threadCount()));
    const int each = (int)m_scratch.size();
    for (int from = 0; from < count; from += each) {
      const int n = std::min(each, count - from);
      std::vector<BelowP> below(n);
      for (int i = 0; i < n; ++i)
        below[i] = belowOf(grid, picture, parts[from + i].first->at, false);
      TParallel::forEach(n, [&](int i) {
        const auto &part = parts[from + i];
        drawTile(picture, part.first->at, part.second, m_scratch[i], below[i]);
        if (!part.first->isMade)
          m_store.make(part.first->id, m_scratch[i].tile);
      });
      for (int i = 0; i < n; ++i) {
        const TileP &tile = parts[from + i].first;
        if (tile->isMade)
          m_store.change(tile->id, parts[from + i].second, m_scratch[i].tile);
        tile->isMade = true;
        tile->state  = Tile::Ready;  // (none of the threads has it)
      }
    }
  }

  double rank(const Grid &grid, const At &at, bool isSeen) const {
    TPoint by;
    if (!grid.isMoved(m_options.view, m_size, by)) by = TPoint();
    const TPointD p =
        m_hasPointer ? m_pointer : TPointD(0.5 * m_size.lx, 0.5 * m_size.ly);
    const double x = (at.first + 0.5) * kSize + by.x - p.x,
                 y = (at.second + 0.5) * kSize + by.y - p.y;
    return x * x + y * y + (isSeen ? 0 : 1e18);
  }

  // The tiles there should be for the view, and no others.
  void provide(Grid &grid) {
    const TCanvasIRect view = seen(grid);
    if (view.isEmpty()) return;
    const std::vector<At> inView = tilesIn(view);
    const std::set<At> isSeen(inView.begin(), inView.end());
    std::vector<At> wanted = inView;
    // one row more is kept than is drawn, for a pan that goes back
    const std::vector<At> near = tilesIn(view, kAround + 1);
    const std::set<At> isNear(near.begin(), near.end());
    const auto &shared =
        &grid == m_next.get() && m_grid ? m_grid.get() : nullptr;
    for (auto it = grid.tiles.begin(); it != grid.tiles.end();) {
      if (isNear.count(it->first)) {
        ++it;
        continue;
      }
      const auto same = shared ? shared->tiles.find(it->first) : t_end();
      if (!shared || same == shared->tiles.end() || same->second != it->second)
        letGo(it->second);
      it = grid.tiles.erase(it);
    }

    const bool isRoom = m_slowColumns.empty();
    std::vector<At> around;
    if (isRoom)
      for (const At &at : tilesIn(view, kAround))
        if (!isSeen.count(at)) around.push_back(at);
    // as many as there may be; those that are there and farther go first
    const std::size_t most = m_tileLimit / kTileBytes;
    std::vector<TileP> tasks;
    std::size_t count    = allTiles().size();
    const auto isMissing = [&](const At &at) { return !grid.tiles.count(at); };
    count += std::count_if(inView.begin(), inView.end(), isMissing);
    for (Grid *g : {m_next ? m_grid.get() : nullptr, &grid}) {
      if (!g) continue;
      const std::vector<At> v = tilesIn(seen(*g));
      const std::set<At> keep(v.begin(), v.end());
      for (auto it = g->tiles.begin(); it != g->tiles.end() && count > most;) {
        const Grid *other = g == m_next.get() ? m_grid.get() : m_next.get();
        const auto same   = other ? other->tiles.find(it->first) : t_end();
        const bool isBoth =
            other && same != other->tiles.end() && same->second == it->second;
        if (keep.count(it->first) || isBoth) {
          ++it;
          continue;
        }
        letGo(it->second);
        it = g->tiles.erase(it);
        --count;
      }
    }
    for (const At &at : around)
      if (isMissing(at) && count < most) wanted.push_back(at), ++count;

    std::vector<At> missing;
    for (const At &at : wanted)
      if (isMissing(at) && contains(grid.area, rectOf(at)))
        missing.push_back(at);
    if (missing.empty()) return;
    if (!grid.picture) {
      // (what it is of has just been looked at)
      if (m_isAgain) return;
      auto picture = record(grid, grid.area, true);
      if (picture->frame.isShared() && !m_below.empty()) {
        forgetBelow();
        picture.reset();
        picture = record(grid, grid.area, true);
      }
      m_slowColumns      = picture->frame.sharedColumns();
      grid.picture       = picture;
    }
    if (grid.picture->frame.isShared()) {
      std::vector<std::pair<TileP, TRect>> now;
      for (const At &at : missing)
        if (isSeen.count(at)) {
          const TileP tile = std::make_shared<Tile>(++m_lastId, at);
          grid.tiles[at]   = tile;
          now.emplace_back(tile, kWhole);
        }
      drawNow(grid, *grid.picture, now);
      grid.picture.reset();  // the scene's own pixels: not for later
      return;
    }
    std::vector<Task> add;
    for (const At &at : missing) {
      Task task;
      task.tile      = std::make_shared<Tile>(++m_lastId, at);
      task.picture   = grid.picture;
      task.below     = belowOf(grid, *grid.picture, at, true);
      task.rank      = rank(grid, at, isSeen.count(at) != 0);
      grid.tiles[at] = task.tile;
      add.push_back(std::move(task));
    }
    m_workers->add(std::move(add));
  }

  // What is to be drawn again for a change: the same call in two tiles is two
  int callsFor(const Grid &grid, const TCanvasIRect &changed) const {
    int count         = 0;
    const auto &parts = grid.parts.m_parts;
    for (const auto &t : grid.tiles) {
      const TCanvasIRect where = intersectRects(changed, rectOf(t.first));
      if (where.isEmpty()) continue;
      const bool isBelow =
          m_part > 0 && isBelowOf(grid) && m_below.count(t.first);
      for (std::size_t i = isBelow ? m_part : 0; i < parts.size(); ++i) {
        if (parts[i].m_kind == Stage::FramePart::Pixels)
          count += !intersectRects(where, parts[i].bounds(grid.area)).isEmpty();
        else
          for (const TCanvasTrace::Call &call : parts[i].m_calls)
            count += !intersectRects(where, call.where).isEmpty();
      }
    }
    return count;
  }

  // Draws again what has changed in tiles that are there; the others know.
  void patch(Grid &grid, const TCanvasIRect &changed) {
    std::vector<std::pair<TileP, TRect>> parts;
    TCanvasIRect all;
    for (auto &t : grid.tiles) {
      Tile &tile = *t.second;
      tile.stale =
          uniteRects(tile.stale, intersectRects(changed, rectOf(t.first)));
      if (!tile.isMade || tile.stale.isEmpty()) continue;
      const TPoint corner(t.first.first * kSize, t.first.second * kSize);
      parts.emplace_back(t.second, fromCanvas(tile.stale) - corner);
      all        = uniteRects(all, tile.stale);
      tile.stale = TCanvasIRect();
    }
    if (!parts.empty()) drawNow(grid, *record(grid, all, false), parts);
  }

  TCanvasIRect areaFor(const Grid &grid) const {
    TCanvasIRect all;
    for (const At &at : tilesIn(seen(grid), kAround + 1))
      all = uniteRects(all, rectOf(at));
    return TCanvasIRect(all.x0 - kMargin, all.y0 - kMargin, all.x1 + kMargin,
                        all.y1 + kMargin);
  }

  // Another set of tiles, of the scene as it is; what is not \p changed is
  // taken over if they are the same apart from that.
  void startNext(const TCanvasIRect *changed, bool isOneByOne, bool isHeld) {
    std::unique_ptr<Grid> grid(new Grid);
    const Grid *from = m_next ? m_next.get() : m_grid.get();
    if (changed) {
      // m_next has been looked at, and is as the scene is
      grid->view = from->view, grid->origin = from->origin;
      grid->scene = from->scene, grid->background = from->background;
      grid->meshes = from->meshes, grid->area = from->area;
      grid->under = from->under, grid->over = from->over;
      grid->parts = from->parts;
      for (const auto &t : from->tiles)
        if (t.second->isMade && t.second->stale.isEmpty() &&
            intersectRects(rectOf(t.first), *changed).isEmpty())
          grid->tiles.insert(t);
    } else {
      grid->view   = m_options.view;
      grid->origin = TPointD(0.5 * m_size.lx, 0.5 * m_size.ly);
    }
    grid->shownView = m_options.view;
    grid->shownSize = m_size;
    if (m_next) {
      // (its tiles that go on are in the new one)
      for (const auto &t : m_next->tiles) {
        const auto in = grid->tiles.find(t.first);
        const auto at = m_grid ? m_grid->tiles.find(t.first) : t_end();
        const bool isKept =
            (in != grid->tiles.end() && in->second == t.second) ||
            (m_grid && at != m_grid->tiles.end() && at->second == t.second);
        if (!isKept) letGo(t.second);
      }
      m_next.reset();
    }
    if (m_grid) {
      m_grid->isOld = true;
      m_grid->picture.reset();  // room for the next one's copies
    }
    m_next = std::move(grid);
    if (!changed) {
      forgetBelow();
      note(*m_next, areaFor(*m_next), Stage::FrameParts());
    }
    m_isAgain    = false;
    m_isOneByOne = isOneByOne;
    m_isHeld     = isHeld;
    provide(*m_next);
  }

  bool isNextBegun() const {
    for (const auto &t : m_next->tiles)
      if (m_workers->isBegun(t.second)) return true;
    return false;
  }

  // The overview

  // From the view's pixels to its
  TAffine toOverview() const {
    return TTranslation(m_overview->origin) * m_overview->view *
           (TTranslation(0.5 * m_size.lx, 0.5 * m_size.ly) * m_options.view)
               .inv();
  }
  // What it is to cover, so many views beyond the view
  TCanvasIRect overviewBox(double reach) const {
    const TRectD box =
        toOverview() * TRectD(-reach * m_size.lx, -reach * m_size.ly,
                              (1 + reach) * m_size.lx, (1 + reach) * m_size.ly);
    if (std::fabs(box.x0) > 1e8 || std::fabs(box.y0) > 1e8 ||
        std::fabs(box.x1) > 1e8 || std::fabs(box.y1) > 1e8)
      return TCanvasIRect();
    return TCanvasIRect(tfloor(box.x0), tfloor(box.y0), tceil(box.x1),
                        tceil(box.y1));
  }
  // Its scale is about right
  bool isOverviewOfScale() const {
    const double scale = std::sqrt(std::fabs(toOverview().det()));
    return scale > 0.6 * kOverviewScale && scale < 1.7 * kOverviewScale;
  }
  bool isOverviewDone() const {
    if (!m_overview || m_isOverviewOld || !isOverviewOfScale()) return false;
    for (const At &at : tilesIn(overviewBox(0.5 * m_overviewReach)))
      if (!m_overview->tiles.count(at)) return false;
    return true;
  }
  bool wantsOverview() const {
    return m_slowColumns.empty() && !m_isOverviewTooLarge && !isOverviewDone();
  }
  bool isAllThere() const {
    if (!m_grid || m_next || m_isMoving || !isThere(*m_grid)) return false;
    for (const auto &t : m_grid->tiles)
      if (!t.second->isMade || !t.second->stale.isEmpty()) return false;
    return true;
  }

  // The scene has changed, in these pixels of the grid's or somewhere.
  void spoilOverview(const Grid &grid, const TCanvasIRect &changed, What what) {
    if (!m_overview || changed.isEmpty()) return;
    // (what is out of the grid's sight may be another too)
    if (what != Some) m_isOverviewHidden = true;
    const TRectD where = TTranslation(m_overview->origin) * m_overview->view *
                         (TTranslation(grid.origin) * grid.view).inv() *
                         TRectD(changed.x0, changed.y0, changed.x1, changed.y1);
    dropFromOverview(TCanvasIRect(tfloor(where.x0) - 2, tfloor(where.y0) - 2,
                                  tceil(where.x1) + 2, tceil(where.y1) + 2));
  }
  void dropFromOverview(const TCanvasIRect &changed) {
    for (auto it = m_overview->tiles.begin(); it != m_overview->tiles.end();)
      if (intersectRects(rectOf(it->first), changed).isEmpty())
        ++it;
      else {
        letGo(it->second);
        it = m_overview->tiles.erase(it);
      }
  }
  // Something may have changed: it is to be looked at again, and what is
  // still to be drawn does not keep the copies.
  void doubtOverview() {
    m_isOverviewTooLarge = false;
    if (!m_overview) return;
    m_isOverviewOld = true;
    for (auto it = m_overview->tiles.begin(); it != m_overview->tiles.end();)
      if (it->second->isMade)
        ++it;
      else {
        letGo(it->second);
        it = m_overview->tiles.erase(it);
      }
  }

  void makeOverview() {
    if (m_overview && !isOverviewOfScale()) letGo(m_overview, nullptr);
    if (!m_overview) {
      m_overview.reset(new Grid);
      m_overview->isOverview = true;
      m_overview->view       = TScale(kOverviewScale) * m_options.view;
      m_isOverviewOld        = false;
    } else if (m_isOverviewOld) {
      dropFromOverview(look(*m_overview, All, Changes()));
      m_isOverviewOld = false;
    }
    m_isOverviewHidden = false;

    Grid &grid             = *m_overview;
    const std::size_t most = m_tileLimit / kTileBytes / kOverviewPart;
    std::vector<At> wanted;
    TCanvasIRect box;
    for (m_overviewReach = kOverviewReach;; m_overviewReach *= 0.8) {
      box    = overviewBox(m_overviewReach);
      wanted = tilesIn(box);
      if (wanted.size() <= most) break;
      if (m_overviewReach < 0.1) {
        m_isOverviewTooLarge = true;
        return letGo(m_overview, nullptr);
      }
    }
    TCanvasIRect all;
    for (const At &at : wanted) all = uniteRects(all, rectOf(at));
    for (auto it = grid.tiles.begin(); it != grid.tiles.end();)
      if (contains(all, rectOf(it->first)))
        ++it;
      else {
        letGo(it->second);
        it = grid.tiles.erase(it);
      }
    if (!contains(grid.area, all) || !contains(all, grid.area))
      note(grid, all, Stage::FrameParts());

    std::vector<Task> add;
    std::shared_ptr<const Picture> picture;
    for (const At &at : wanted) {
      if (grid.tiles.count(at)) continue;
      if (!picture) {
        picture = record(grid, all, true);
        if (picture->frame.isShared()) {
          m_isOverviewTooLarge = true;
          return letGo(m_overview, nullptr);
        }
      }
      Task task;
      task.tile       = std::make_shared<Tile>(++m_lastId, at);
      task.picture    = picture;
      const double x  = (at.first + 0.5) * kSize - 0.5 * (box.x0 + box.x1),
                   y  = (at.second + 0.5) * kSize - 0.5 * (box.y0 + box.y1);
      task.rank       = x * x + y * y;
      task.isOverview = true;
      grid.tiles[at]  = task.tile;
      add.push_back(std::move(task));
    }
    m_workers->add(std::move(add));
  }

  void giveRegions() {
    Regions visitor;
    visitFrame(visitor, m_scene, m_row, m_options);
  }

  void update(What what, const Changes &changes);
  void showTiles();
};

//-----------------------------------------------------------------------------

void ViewerPicture::Tiles::Imp::update(What what, const Changes &changes) {
  collect();
  if (what != View) doubtOverview();
  TPoint by;

  // the next one in its place, once all of it that is in view is there
  const auto change = [&] {
    if (!m_next || !isThere(*m_next)) return;
    letGo(m_grid, m_next.get());
    m_grid   = std::move(m_next);
    m_isHeld = false;
    if (m_isAgain) what = All;
    m_isAgain = false;
  };
  change();

  if (m_next && !m_next->isMoved(m_options.view, m_size, by)) {
    // the view is another than the one it is for
    if (m_isHeld && isNextBegun()) {
      // or there would never be a picture while the view goes on changing
      if (what != View) m_isAgain = true, giveRegions();
      return;
    }
    if (m_isAgain) what = All;
    m_isAgain = false;
    letGo(m_next, m_grid.get());
  }

  if (!m_next && (!m_grid || m_grid->isOld ||
                  !m_grid->isMoved(m_options.view, m_size, by))) {
    const bool isSameScene = m_grid && m_grid->scene == m_scene && what == View;
    if (m_grid && isSameScene && m_isMoving && m_gesture != Gesture::Hold)
      return;  // the tiles there are, until it stops
    const bool isHeld = !isSameScene || m_gesture == Gesture::Hold;
    if (!isSameScene) m_isOverviewHidden = true;  // nobody has compared
    startNext(nullptr, !isHeld && m_gesture == Gesture::Sharpen, isHeld);
    change();
    return;
  }

  Grid *grid = m_next ? m_next.get() : m_grid.get();
  if (what != View && m_next && m_isAgain) {
    giveRegions();
    return;  // when it is there
  }
  if (what != View) {
    Grid before;
    if (m_next) before = *grid;  // should it have to wait
    const TCanvasIRect changed = look(*grid, what, changes);
    spoilOverview(*grid, changed, what);
    if (!changed.isEmpty()) {
      double pixels = 0;
      for (const auto &t : grid->tiles)
        pixels += area(intersectRects(changed, rectOf(t.first)));
      if (pixels > double(m_size.lx) * m_size.ly / kLarge ||
          (what != Some && callsFor(*grid, changed) > kMany)) {
        if (m_next && isNextBegun()) {
          *m_next   = std::move(before);
          m_isAgain = true;
          return;
        }
        startNext(&changed, false, true);
        change();
        return;
      }
      grid->picture.reset();
      patch(*grid, changed);
    }
  }
  patch(*grid, TCanvasIRect());  // what was still being drawn

  // Beyond what is looked after
  if (!m_isAgain) {
    TCanvasIRect all;
    for (const At &at : tilesIn(seen(*grid), kAround))
      all = uniteRects(all, rectOf(at));
    if (!contains(grid->area, all)) {
      if (what == View) {
        // before nothing can be compared any more
        const TCanvasIRect changed = look(*grid, All, Changes());
        spoilOverview(*grid, changed, All);
        if (!changed.isEmpty()) patch(*grid, changed);
      }
      grid->picture.reset();
      forgetBelow();  // (a change is seen in the area only)
      note(*grid, areaFor(*grid), Stage::FrameParts());
    }
  }
  provide(*grid);
  change();
}

void ViewerPicture::Tiles::Imp::showTiles() {
  m_places.clear();
  const bool isHeld = m_grid && m_next && m_isHeld;
  const auto show   = [&](Grid &grid) {
    if (!isHeld)
      grid.shownView = m_options.view, grid.shownSize = m_size;
    else if (&grid != m_grid.get())
      grid.shownView = m_grid->shownView, grid.shownSize = m_grid->shownSize;
    TPoint by;
    const bool isMoved = grid.isMoved(grid.shownView, grid.shownSize, by);
    const TAffine aff =
        isMoved
            ? TAffine(TTranslation(by.x, by.y))
            : TTranslation(0.5 * grid.shownSize.lx, 0.5 * grid.shownSize.ly) *
                  grid.shownView *
                  (TTranslation(grid.origin) * grid.view).inv();
    for (const auto &t : grid.tiles) {
      if (!t.second->isMade) continue;
      const TAffine place =
          aff * TTranslation(t.first.first * kSize, t.first.second * kSize);
      const TRectD box = place * TRectD(0, 0, kSize, kSize);
      if (box.x1 > 0 && box.y1 > 0 && box.x0 < m_size.lx && box.y0 < m_size.ly)
        m_places.push_back({t.second->id, place, isMoved, grid.view,
                            grid.origin - TPointD(t.first.first * kSize,
                                                  t.first.second * kSize),
                            grid.isOverview});
    }
  };
  if (m_overview && !m_isOverviewHidden && m_grid) {
    // unless the tiles are all there
    TPoint by;
    const TAffine &view    = isHeld ? m_grid->shownView : m_options.view;
    const TDimension &size = isHeld ? m_grid->shownSize : m_size;
    bool isCovered         = m_grid->isMoved(view, size, by);
    if (isCovered)
      for (const At &at : tilesIn(
               TCanvasIRect(-by.x, -by.y, size.lx - by.x, size.ly - by.y))) {
        const auto it = m_grid->tiles.find(at);
        isCovered &= it != m_grid->tiles.end() && it->second->isMade;
      }
    if (!isCovered) show(*m_overview);
  }
  if (m_grid) show(*m_grid);
  if (m_next && m_isOneByOne) show(*m_next);
}

//-----------------------------------------------------------------------------

ViewerPicture::Tiles::Tiles(TileStore &store, std::function<void()> isReady)
    : m_imp(new Imp(store, std::move(isReady))) {}

ViewerPicture::Tiles::~Tiles() {}

bool ViewerPicture::Tiles::draw(const TDimension &size, ToonzScene *scene,
                                int row, const Options &options, What what,
                                const Changes &changes, bool isMoving) {
  if (!TVectorRasterizer::isAvailable() || options.in3d || size.lx <= 0 ||
      size.ly <= 0)
    return false;
  m_imp->m_size     = size;
  m_imp->m_scene    = scene;
  m_imp->m_row      = row;
  m_imp->m_options  = options;
  m_imp->m_isMoving = isMoving;
  m_imp->update(what, changes);
  m_imp->showTiles();
  return true;
}

const std::vector<ViewerPicture::Tiles::Place> &ViewerPicture::Tiles::places()
    const {
  return m_imp->m_places;
}

TAffine ViewerPicture::Tiles::shownView() const {
  return isHeld() ? m_imp->m_grid->shownView : m_imp->m_options.view;
}

bool ViewerPicture::Tiles::isHeld() const {
  return m_imp->m_next && m_imp->m_isHeld && m_imp->m_grid;
}

bool ViewerPicture::Tiles::isBusy() const {
  const Imp &imp = *m_imp;
  if (imp.m_next || !imp.m_grid) return imp.m_scene != nullptr;
  if (imp.m_isMoving) return false;
  for (const At &at : tilesIn(imp.seen(*imp.m_grid))) {
    const auto it = imp.m_grid->tiles.find(at);
    if (it == imp.m_grid->tiles.end() || !it->second->isMade ||
        !it->second->stale.isEmpty())
      return true;
  }
  return false;
}

void ViewerPicture::Tiles::finish(bool andAround) {
  Imp &imp = *m_imp;
  if (!imp.m_scene) return;
  imp.m_isMoving           = false;
  const auto isAroundThere = [&] {
    for (const auto &t : imp.m_grid->tiles)
      if (!t.second->isMade || !t.second->stale.isEmpty()) return false;
    return true;
  };
  imp.update(View, Changes());
  for (int idle = 0;
       idle < 3 && (isBusy() || (andAround && !isAroundThere()));) {
    // (nothing to wait for: what is missing will not come of that)
    idle = imp.m_workers->wait() ? 0 : idle + 1;
    imp.update(View, Changes());
  }
  imp.showTiles();
}

bool ViewerPicture::Tiles::hasIdleWork() const {
  const Imp &imp = *m_imp;
  return imp.isAllThere() && (!imp.m_below.empty() || imp.wantsOverview());
}

void ViewerPicture::Tiles::doIdleWork(bool andWait) {
  Imp &imp = *m_imp;
  if (hasIdleWork()) {
    imp.forgetBelow();
    if (imp.wantsOverview()) imp.makeOverview();
  }
  if (!andWait) return;
  do imp.collect();
  while (imp.m_workers->wait());
}

TRaster32P ViewerPicture::Tiles::read(const TRect &rect) {
  Imp &imp = *m_imp;
  TRaster32P ras(rect.getSize());
  ras->clear();
  const TRect inside = rect * TRect(imp.m_size);
  if (!imp.m_scene || inside.isEmpty()) return ras;
  Grid grid;
  const Grid *like = imp.m_next ? imp.m_next.get() : imp.m_grid.get();
  TPoint by;
  if (like && like->isMoved(imp.m_options.view, imp.m_size, by))
    grid.view = like->view, grid.origin = like->origin;
  else {
    grid.view   = imp.m_options.view;
    grid.origin = TPointD(0.5 * imp.m_size.lx, 0.5 * imp.m_size.ly);
    by          = TPoint();
  }
  const TCanvasIRect area = toCanvas(inside - by);
  const auto picture      = imp.record(grid, area, false);
  Scratch scratch;
  for (const At &at : tilesIn(area)) {
    const TPoint corner(at.first * kSize, at.second * kSize);
    const TRect part = fromCanvas(intersectRects(area, rectOf(at)));
    const TRect only = part - corner;
    drawTile(*picture, at, only, scratch);
    ras->copy(scratch.tile->extract(only.x0, only.y0, only.x1, only.y1),
              part.getP00() + by - rect.getP00());
  }
  return ras;
}

const std::vector<int> &ViewerPicture::Tiles::slowColumns() const {
  return m_imp->m_slowColumns;
}

void ViewerPicture::Tiles::setGesture(Gesture gesture) {
  m_imp->m_gesture = gesture;
}
ViewerPicture::Gesture ViewerPicture::Tiles::gesture() const {
  return m_imp->m_gesture;
}

void ViewerPicture::Tiles::setPointer(const TPointD &pos) {
  m_imp->m_pointer    = pos;
  m_imp->m_hasPointer = true;
}

void ViewerPicture::Tiles::setLimits(std::size_t tileBytes,
                                     std::size_t copyBytes) {
  Imp &imp        = *m_imp;
  imp.m_tileLimit = tileBytes;
  // the threads' tiles and layers, and those of what is drawn at once
  const std::size_t others =
      (imp.m_workers->threadCount() + 2 * TParallel::threadCount()) * 3 *
      kTileBytes;
  imp.m_copies.setLimit(copyBytes > others ? copyBytes - others : 0);
}

std::size_t ViewerPicture::Tiles::tileBytes() const {
  return m_imp->allTiles().size() * kTileBytes;
}

std::size_t ViewerPicture::Tiles::copyBytes() const {
  std::size_t bytes = m_imp->m_copies.bytes();
  for (const Grid *grid : {m_imp->m_grid.get(), m_imp->m_next.get()})
    if (grid && grid->picture) bytes += grid->picture->frame.bytes();
  bytes += m_imp->m_scratch.size() * 3 * kTileBytes;
  return bytes + m_imp->m_workers->threadCount() * 3 * kTileBytes;
}

void ViewerPicture::Tiles::clear() { m_imp->clear(); }
