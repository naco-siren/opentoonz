#pragma once

#ifndef VIEWERTILES_H
#define VIEWERTILES_H

// The picture of ViewerPicture::draw() in tiles that stay where they are in
// the scene (section 8 of doc/nexttoonz_native_shell_tools.md): a pan moves
// them, and only what comes into view is drawn. Large changes are drawn by
// threads of its own, of a copy of the frame (toonz/frozenframe.h).

#include "toonz/viewer/viewerpicture.h"

#include <functional>
#include <memory>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace ViewerPicture {

//! Where the pixels of the tiles are kept: the graphics card's memory.
class TileStore {
public:
  virtual ~TileStore() {}
  //! A tile there was not before, Tiles::c_size pixels wide and high, its
  //! bottom row first. Called by any thread, by several at the same time. It
  //! is not shown before the thread that calls draw() has been told.
  virtual void make(int id, const TRaster32P &pixels) = 0;
  //! Other pixels, \p where, of one that may be on screen: to be seen from
  //! the next picture on.
  virtual void change(int id, const TRect &where, const TRaster32P &pixels) = 0;
  //! Not in any picture from now on. The number does not come again.
  virtual void drop(int id) = 0;
};

//! What is on screen while the view is zoomed or turned.
enum class Gesture {
  //! The tiles there are, larger, smaller or turned; when it stops they are
  //! replaced one by one, from the pointer outwards.
  Sharpen,
  //! The same, and they are replaced all at once.
  Together,
  //! The last picture as it was, until all of the next one is there.
  Hold
};

//! All but its constructor and what TileStore says is for one thread, the
//! one that changes the scene.
class DVAPI Tiles {
public:
  static const int c_size = 512;

  //! \p isReady is called by other threads: draw() has something new to
  //! show, though nothing has changed.
  Tiles(TileStore &store, std::function<void()> isReady);
  ~Tiles();
  Tiles(const Tiles &)            = delete;
  Tiles &operator=(const Tiles &) = delete;

  //! What can be other than the last time: only the view; that, and what
  //! Changes says; or anything.
  enum What { View, Some, All };

  //! Brings the tiles up to date as far as that is done at once, and has the
  //! rest drawn. \p isMoving: the view is being zoomed or turned, another
  //! one comes soon. False: nothing can be shown (Options::in3d, no
  //! rasteriser).
  bool draw(const TDimension &size, ToonzScene *scene, int row,
            const Options &options, What what,
            const Changes &changes = Changes(), bool isMoving = false);

  //! Which tiles to show, the lowest first: from a tile's pixels, counted
  //! from its bottom left corner, to the view's, counted from there too.
  struct Place {
    int id;
    TAffine aff;
    bool isMoved;  //!< By whole pixels, and nothing else.
    //! Options::view and Options::origin that ViewerPicture::draw() gives the
    //! same pixels with: those of the view the tile was made for. (A view
    //! that has been moved since has other last bits.)
    TAffine view;
    TPointD origin;
    bool isOverview;  //!< Of doIdleWork(): what is above it hides it.
  };
  const std::vector<Place> &places() const;
  //! The view that is shown: draw()'s, except with Gesture::Hold.
  TAffine shownView() const;
  //! What is shown is as it was: the next picture comes all at once.
  bool isHeld() const;
  //! Something in view is still being drawn, or may be out of date.
  bool isBusy() const;
  //! Waits for that, and what is around it too if \p andAround.
  void finish(bool andAround = false);
  //! Everything in view and around it is there, and there is something to do
  //! that nobody waits for: the overview, a picture of the view and what is
  //! far around it, in a quarter of its size, for where there are no tiles
  //! yet: after a fast pan, and around the view as it was while it is zoomed
  //! out. It is not shown once the tiles are there. And what is only good for
  //! a change that goes on is let go of.
  bool hasIdleWork() const;
  //! When nothing has happened for a while. Looks at the scene, which takes as
  //! long as another frame does, and has what is missing drawn after all else.
  //! Nobody is told when it is there. \p andWait: until it is.
  void doIdleWork(bool andWait = false);
  //! The scene as it is now in a rectangle of the view, with nothing kept.
  TRaster32P read(const TRect &rect);

  //! The columns whose rasters have no room in the memory there is: whoever
  //! calls draw() has to wait for them each time.
  const std::vector<int> &slowColumns() const;

  void setGesture(Gesture gesture);
  Gesture gesture() const;
  //! What is drawn first is what is near, in the view's pixels.
  void setPointer(const TPointD &pos);

  //! Of the store, and of the copies of the scene and what is drawn on. The
  //! tiles in view are not counted out: with less there are fewer around.
  void setLimits(std::size_t tileBytes, std::size_t copyBytes);
  std::size_t tileBytes() const;
  std::size_t copyBytes() const;

  //! Lets go of everything; waits for what is being drawn.
  void clear();

private:
  struct Imp;
  std::unique_ptr<Imp> m_imp;
};

}  // namespace ViewerPicture

#endif  // VIEWERTILES_H
