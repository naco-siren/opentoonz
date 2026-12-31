#pragma once

#ifndef SOUNDMIX_H
#define SOUNDMIX_H

// The sound of a sheet, taken from it: what TXsheet::makeSound() and the sound
// columns mix, and what can be mixed on another thread while the sheet is
// worked on (section 12 of doc/nexttoonz_native_shell_tools.md).

#include "tsound.h"

#include <atomic>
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

class TXsheet;
class TXshSoundColumn;

struct DVAPI SoundMix {
  //! A ColumnLevel; in frames.
  struct Piece {
    TSoundTrackP track;   //!< Its samples are never written to again.
    int frameCount  = 0;  //!< Of all of the sound.
    int startFrame  = 0;  //!< Where that would begin.
    int startOffset = 0, endOffset = 0;  //!< What is not heard of it.
    bool operator==(const Piece &p) const {
      return track.getPointer() == p.track.getPointer() &&
             frameCount == p.frameCount && startFrame == p.startFrame &&
             startOffset == p.startOffset && endOffset == p.endOffset;
    }
  };
  struct Column {
    std::vector<Piece> pieces;  //!< One after the other.
    double volume = 1;
    bool operator==(const Column &c) const {
      return volume == c.volume && pieces == c.pieces;
    }
  };

  std::vector<Column> columns;
  int fromFrame = 0, toFrame = 0;  //!< This one no longer.
  double frameRate = 24;
  TSoundTrackFormat format;

  //! Nothing sounds; mix() is null then.
  bool isEmpty() const { return columns.empty() || toFrame <= fromFrame; }
  bool operator==(const SoundMix &m) const;
  bool operator!=(const SoundMix &m) const { return !(*this == m); }

  static Column columnOf(TXshSoundColumn &column);

  //! What the viewer lets hear of a sheet, all of its frames: of the columns
  //! with an open eye, in the format of the first one's first sound.
  static SoundMix ofViewer(TXsheet &sheet, double frameRate);

  //! On any thread. Null also once \p isCancelled.
  TSoundTrackP mix(const std::atomic<bool> *isCancelled = nullptr) const;

  //! Of one column, not as loud as that is, in the format.
  static TSoundTrackP mixPieces(const std::vector<Piece> &pieces, int fromFrame,
                                int toFrame, double frameRate,
                                const TSoundTrackFormat &format);
};

#endif
