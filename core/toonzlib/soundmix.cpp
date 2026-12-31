#include "toonz/soundmix.h"

#include "toonz/txsheet.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#include "tconst.h"
#include "tsop.h"

bool SoundMix::operator==(const SoundMix &m) const {
  TSoundTrackFormat mine = format;
  return columns == m.columns && fromFrame == m.fromFrame &&
         toFrame == m.toFrame && frameRate == m.frameRate && mine == m.format;
}

SoundMix::Column SoundMix::columnOf(TXshSoundColumn &column) {
  Column all;
  all.volume = column.getVolume();
  for (int i = 0; const ColumnLevel *l = column.getColumnLevel(i); ++i) {
    TXshSoundLevel *sound = l->getSoundLevel();
    if (!sound) continue;
    Piece piece;
    piece.track       = sound->getSoundTrack();
    piece.frameCount  = sound->getFrameCount();
    piece.startFrame  = l->getStartFrame();
    piece.startOffset = l->getStartOffset();
    piece.endOffset   = l->getEndOffset();
    all.pieces.push_back(piece);
  }
  return all;
}

SoundMix SoundMix::ofViewer(TXsheet &sheet, double frameRate) {
  SoundMix all;
  all.frameRate = frameRate;
  all.toFrame   = sheet.getFrameCount();
  for (int i = 0; i < sheet.getColumnCount(); ++i) {
    TXshColumn *column     = sheet.getColumn(i);
    TXshSoundColumn *sound = column ? column->getSoundColumn() : nullptr;
    if (!sound || sound->isEmpty() || !sound->isCamstandVisible()) continue;
    Column one = columnOf(*sound);
    // (a file that is not there: its sound level has no track)
    bool hasAny = false;
    for (const Piece &piece : one.pieces) {
      if (!piece.track) continue;
      if (!hasAny && all.columns.empty()) all.format = piece.track->getFormat();
      hasAny = true;
    }
    if (hasAny) all.columns.push_back(std::move(one));
  }
  return all;
}

// TXshSoundColumn::getOverallSoundTrack()
TSoundTrackP SoundMix::mixPieces(const std::vector<Piece> &pieces,
                                 int fromFrame, int toFrame, double fps,
                                 const TSoundTrackFormat &format) {
  double samplePerFrame = format.m_sampleRate / fps;

  // In seconds
  double duration = double(toFrame - fromFrame) / fps;

  // Seconds to Sample  (it is more accurate than using sampleCount
  double dsamp = duration * format.m_sampleRate;
  TINT32 lsamp = (TINT32)dsamp;
  if ((double)lsamp < dsamp - TConsts::epsilon) lsamp++;

  TSoundTrackP overallSoundTrack;

  try {
    overallSoundTrack = TSoundTrack::create(format, lsamp);
  } catch (TSoundDeviceException &) {
  }

  // Blank the whole track
  overallSoundTrack->blank(0, lsamp);

  for (const Piece &l : pieces) {
    // Check if the soundtrack is inside the frame Range.
    int levelStartFrame = l.startFrame + l.startOffset;
    int levelEndFrame =
        levelStartFrame + l.frameCount - l.startOffset - l.endOffset;
    // If the soundSequence is completely before fromFrame I will skip it
    if ((levelStartFrame < fromFrame && levelEndFrame < fromFrame)) continue;
    // If the soundSequence is after toFrame I don't check the others (that
    // comes later..)
    if ((levelStartFrame > toFrame && levelEndFrame > toFrame)) break;

    // Extract the right soundTrack (using the offsets)
    // (pay attention to convert it before)
    if (!l.track) continue;
    TSoundTrackP soundTrack = TSop::convert(l.track, format);

    int s0delta = 0;
    if (fromFrame > levelStartFrame) s0delta = fromFrame - levelStartFrame;

    int s0 = (l.startOffset + s0delta) * samplePerFrame;

    int s1delta = 0;
    if (toFrame < levelEndFrame) s1delta = levelEndFrame - toFrame;
    int s1 = (l.frameCount - l.endOffset - s1delta) * samplePerFrame;

    if (s1 > 0 && s1 >= s0) {
      soundTrack = soundTrack->extract(s0, s1);
      overallSoundTrack->copy(
          soundTrack, int((levelStartFrame - fromFrame) * samplePerFrame));
    }
  }
  return overallSoundTrack;
}

// TXshSoundColumn::mixingTogether()
TSoundTrackP SoundMix::mix(const std::atomic<bool> *isCancelled) const {
  TSoundTrackP mix;
  if (isEmpty()) return mix;
  for (size_t j = 0; j < columns.size(); ++j) {
    if (isCancelled && *isCancelled) return TSoundTrackP();
    const Column &c = columns[j];
    if (j == 0) {
      mix = mixPieces(c.pieces, fromFrame, toFrame, frameRate, format);
      TSoundTrackP mixedTrack =
          TSoundTrack::create(mix->getFormat(), mix->getSampleCount());
      mix = TSop::mix(mixedTrack, mix, 1.0, c.volume);
      continue;
    }
    if (c.volume == 0 || c.pieces.empty()) continue;
    mix = TSop::mix(mix,
                    mixPieces(c.pieces, fromFrame, toFrame, frameRate, format),
                    1.0, c.volume);
  }

  // Per ora perche mov vuole solo 16 bit
  TSoundTrackFormat fmt = mix->getFormat();
  if (fmt.m_bitPerSample == 8) {
    fmt.m_bitPerSample = 16;
    fmt.m_sampleType   = TSound::INT;
    // 8-bits signed don't play on windows
    mix = TSop::convert(mix, fmt);
  }
  return mix;
}
