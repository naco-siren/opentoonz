

#include "tnzsound.h"
// #include "tpluginmanager.h"
#include "tsound_io.h"
#include "tfiletype.h"

#include "wav/tsio_wav.h"
#include "aiff/tsio_aiff.h"
#include "raw/tsio_raw.h"

// static TPluginInfo info("soundIOPlugin");

void initSoundIo() {
  TSoundTrackReader::define("wav", TSoundTrackReaderWav::create);
  TSoundTrackWriter::define("wav", TSoundTrackWriterWav::create);
  TFileType::declare("wav", TFileType::AUDIO_LEVEL);

  TSoundTrackReader::define("aiff", TSoundTrackReaderAiff::create);
  TSoundTrackWriter::define("aiff", TSoundTrackWriterAiff::create);
  TFileType::declare("aiff", TFileType::AUDIO_LEVEL);

  TSoundTrackReader::define("aif", TSoundTrackReaderAiff::create);
  TSoundTrackWriter::define("aif", TSoundTrackWriterAiff::create);
  TFileType::declare("aif", TFileType::AUDIO_LEVEL);

  TSoundTrackReader::define("raw", TSoundTrackReaderRaw::create);
  TSoundTrackWriter::define("raw", TSoundTrackWriterRaw::create);
  TFileType::declare("raw", TFileType::AUDIO_LEVEL);

  // mp3, ogg, flac, m4a, aac through ffmpeg: registered by the desktop
  // hosts since step 13d of doc/nexttoonz_core_noqt.md (ffmpegio.h)
  // return &info;
}
