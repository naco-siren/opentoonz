// The formats through ffmpeg, registered by the desktop hosts (ffmpegio.h,
// step 13d of doc/nexttoonz_core_noqt.md). What image's initImageIo() and
// sound's initSoundIo() registered before 13d, in the same order and under
// the same conditions.

#include "ffmpegio.h"

#include "tfiletype.h"
#include "tiio.h"
#include "tlevel_io.h"
#include "tsound_io.h"

#include "thirdparty.h"

#include "../image/ffmpeg/tiio_apng.h"
#include "../image/ffmpeg/tiio_ff_mov.h"
#include "../image/ffmpeg/tiio_ffmpeg.h"
#include "../image/ffmpeg/tiio_gif.h"
#include "../image/ffmpeg/tiio_mp4.h"
#include "../image/ffmpeg/tiio_webm.h"
#include "../sound/ffmpeg/tsio_ffmpeg.h"
#include "../image/sprite/tiio_sprite.h"

void initSpriteSheetIo() {
  // as initImageIo() did before step 14d, whatever its lightVersion
  TLevelWriter::define("spritesheet", TLevelWriterSprite::create, true);
  TFileType::declare("spritesheet", TFileType::RASTER_LEVEL);
  Tiio::defineWriterProperties("spritesheet",
                               new Tiio::SpriteWriterProperties());
}

void initFfmpegIo(int formats) {
  if (!ThirdParty::checkFFmpeg()) return;

  // from initImageIo()
  if (formats & FfmpegMovies) {
#if !defined(_WIN32) || defined(x64) || (defined(_WIN32) && defined(__GNUC__))
    if (Ffmpeg::checkFormat("webm")) {
      TLevelWriter::define("webm", TLevelWriterWebm::create, true);
      TLevelReader::define("webm", TLevelReaderWebm::create);
      TFileType::declare("webm", TFileType::RASTER_LEVEL);
      Tiio::defineWriterProperties("webm", new Tiio::WebmWriterProperties());
    }
    if (Ffmpeg::checkFormat("gif")) {
      TLevelWriter::define("gif", TLevelWriterGif::create, true);
      TLevelReader::define("gif", TLevelReaderGif::create);
      TFileType::declare("gif", TFileType::RASTER_LEVEL);
      Tiio::defineWriterProperties("gif", new Tiio::GifWriterProperties());
    }
    if (Ffmpeg::checkFormat("mp4")) {
      TLevelWriter::define("mp4", TLevelWriterMp4::create, true);
      TLevelReader::define("mp4", TLevelReaderMp4::create);
      TFileType::declare("mp4", TFileType::RASTER_LEVEL);
      Tiio::defineWriterProperties("mp4", new Tiio::Mp4WriterProperties());
    }
    if (Ffmpeg::checkFormat("apng")) {
      TLevelWriter::define("apng", TLevelWriterAPng::create, true);
      TLevelReader::define("apng", TLevelReaderAPng::create);
      TFileType::declare("apng", TFileType::RASTER_LEVEL);
      Tiio::defineWriterProperties("apng", new Tiio::APngWriterProperties());
    }
    TLevelReader::define("webp", TLevelReaderFFmpeg::create);
    TFileType::declare("webp", TFileType::RASTER_LEVEL);
    TLevelReader::define("ffvideo", TLevelReaderFFmpeg::create);
    TFileType::declare("ffvideo", TFileType::RASTER_LEVEL);

    // mov and 3gp (initImageIo() registered them unless lightVersion; nothing
    // calls it with lightVersion)
    if (Ffmpeg::checkFormat("mov")) {
      TLevelWriter::define("mov", TLevelWriterFFMov::create, true);
      TLevelReader::define("mov", TLevelReaderFFMov::create);
      TFileType::declare("mov", TFileType::RASTER_LEVEL);
      Tiio::defineWriterProperties("mov", new Tiio::FFMovWriterProperties());
    }
    if (Ffmpeg::checkFormat("3gp")) {
      TLevelReader::define("3gp", TLevelReaderFFmpeg::create);
      TFileType::declare("3gp", TFileType::RASTER_LEVEL);
    }
#endif
  }

  // from initSoundIo()
  if (!(formats & FfmpegAudio)) return;
  TSoundTrackReader::define("mp3", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("mp3", TFileType::AUDIO_LEVEL);
  TSoundTrackReader::define("ogg", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("ogg", TFileType::AUDIO_LEVEL);
  TSoundTrackReader::define("flac", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("flac", TFileType::AUDIO_LEVEL);
  TSoundTrackReader::define("m4a", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("m4a", TFileType::AUDIO_LEVEL);
  TSoundTrackReader::define("aac", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("aac", TFileType::AUDIO_LEVEL);
  TSoundTrackReader::define("ffaudio", TSoundTrackReaderFFmpeg::create);
  TFileType::declare("ffaudio", TFileType::AUDIO_LEVEL);
}
