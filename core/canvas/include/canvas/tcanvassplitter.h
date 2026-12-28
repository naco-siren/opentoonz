#pragma once

#ifndef TCANVASSPLITTER_H
#define TCANVASSPLITTER_H

#include "canvas/tcanvaspart.h"
#include "canvas/tcanvasrecorder.h"

//! Keeps a drawing to be made by several threads, with the same pixels as if
//! the calls had been handed on one after the other.
/*!
  The drawing is cut into pieces: a call that draws, with the transform it is
  made in; or, where a clip is set, everything up to the end of the clip. A
  piece touches a rectangle of the picture, and has to wait for the earlier
  ones that touch the same pixels. All others can be drawn at the same time,
  onto the same raster, each by a canvas of its own.
*/
class TNZCANVAS_API TCanvasSplitter final : public TCanvasBoundsKeeper {
public:
  class Piece {
    friend class TCanvasSplitter;
    std::shared_ptr<const std::vector<TCanvasAffine>> m_concats;
    TCanvasDisplayList m_list;
    TCanvasIRect m_where;
    double m_margin = 0;  // of a stroked path, around it
    int m_waitsFor  = 0;
    std::vector<int> m_next;

  public:
    void draw(TCanvas &canvas) const;
    //! On a canvas whose pixels are others: \p toCanvas is put together with
    //! the first transform before it is rounded, so that the pixels are
    //! those of a drawing that was made for that canvas.
    void draw(TCanvas &canvas, const TCanvasAffine &toCanvas) const;
    const TCanvasIRect &where() const { return m_where; }
    //! Whether it can draw anything in \p rect. Closer than where(): a line
    //! around the picture touches only what is along it.
    bool touches(const TCanvasIRect &rect) const;
    //! Whether nothing is seen in \p rect of what is below it. It may say no
    //! where that is so: only a polygon of one opaque colour with hard edges
    //! is looked at.
    bool covers(const TCanvasIRect &rect) const;
    //! How many pieces have to be drawn before this one,
    int waitsFor() const { return m_waitsFor; }
    //! and which wait for this one: their places in the drawing.
    const std::vector<int> &next() const { return m_next; }
  };

  explicit TCanvasSplitter(const TCanvasIRect &device);

  //! What has been drawn, in that order. The canvas is not to be drawn on
  //! after that.
  std::vector<Piece> takePieces();
  //! What the pixels it had to copy take.
  std::size_t copiedBytes() const { return m_copiedBytes; }

protected:
  void onSave() override;
  void onRestore() override;
  void onConcat(const TCanvasAffine &aff) override;
  void onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                  TCanvasClipOp op, bool antialias) override;
  void onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) override;
  void onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                  const TCanvasPaint &paint) override;
  void onFillPathAndClip(const TCanvasPath &path, TCanvasFillRule rule,
                         const TCanvasPaint &paint) override;
  void onStrokePath(const TCanvasPath &path, const TCanvasPen &pen,
                    const TCanvasPaint &paint) override;
  void onDrawMesh(const TCanvasMesh &mesh, const TCanvasPaint &paint) override;
  void onDrawImage(const TCanvasImage &image, const TCanvasAffine &imageToLocal,
                   const TCanvasImageOptions &options) override;

private:
  typedef std::shared_ptr<const std::vector<TCanvasAffine>> Concats;
  std::vector<Concats> m_concats;  // for each save()
  std::vector<Piece> m_pieces;
  // for each square of the picture the last piece that touches it; -1: none
  int m_square, m_across;
  std::vector<int> m_last;
  // The piece that goes on until a clip ends, with the saveCount() it was
  // set at; -1: none
  Piece m_open;
  int m_openAt = -1;
  std::vector<std::pair<std::uint64_t, std::shared_ptr<const void>>> m_pixels;
  std::size_t m_copiedBytes = 0;

  void open();
  void add(TCanvasOp op, const TCanvasIRect &where, double margin = 0);
  void close(Piece &&piece);
  TCanvasImage keep(const TCanvasImage &image);
  TCanvasPaint keep(const TCanvasPaint &paint);
};

#endif  // TCANVASSPLITTER_H
