#include "tiio_psd.h"
#include "trasterimage.h"
#include "timageinfo.h"

#include <memory>
#include <string>
#include <vector>

#ifndef _WIN32
#include <iconv.h>
#else
#include <windows.h>
#endif

#ifdef QT_CORE_LIB
// tiio_psd_qt.cpp
std::string psdLayerNameWithQt(const std::string &utf8, const char *encoding);
#endif

namespace {

// The layer names of psd files are looked up in this encoding: the
// preference's value, which nothing ever set or saved ("Fixed to SJIS for
// now", Preferences::getLayerNameEncoding(); decision Q14-C of
// doc/nexttoonz_core_noqt.md).
const char kLayerNameEncoding[] = "SJIS";

// A layer's name from a file name (UTF-8) as the file stores it: through
// QTextCodec in the build with Qt, as before; without Qt, Code Page 932.
std::string layerNameBytes(const std::string &utf8) {
#ifdef QT_CORE_LIB
  return psdLayerNameWithQt(utf8, kLayerNameEncoding);
#else
  return psdLayerNameWithIconv(utf8);
#endif
}

}  // namespace

// forward declaration
// class TImageReaderLayerPsd;

// if path = :
//  filename.psd                to load float image. TLevel frames number is 1
//  filename#layerId.psd        to load only one psd layer from layerId. TLevel
//  frames number is 1
//  filename#layerId#frames.psd to load only one psd layer from layerId. TLevel
//  frames number is psd layers number
//  filename#layerId#group.psd  to load only one psd layer from layerId. TLevel
//  frames number is psd layers folder number
//                              where fodler is the folder belongs psd layer.

TLevelReaderPsd::TLevelReaderPsd(const TFilePath &path)
    : TLevelReader(path), m_path(path), m_layerId(0) {
  // owned here until the constructor returns: looking a layer up by its
  // name throws when the file has no such layer, and the reader leaked
  // then (known issue 81)
  std::unique_ptr<TPSDReader> psdreader(new TPSDReader(m_path));
  TPSDHeaderInfo header = psdreader->getPSDHeaderInfo();
  m_lx                  = header.cols;
  m_ly                  = header.rows;
  m_layersCount         = header.layersCount;
  // set m_info
  m_info                   = new TImageInfo();
  m_info->m_lx             = m_lx;
  m_info->m_ly             = m_ly;
  m_info->m_dpix           = header.hres;
  m_info->m_dpiy           = header.vres;
  m_info->m_bitsPerSample  = header.depth;
  m_info->m_samplePerPixel = header.channels;

  // QString::split("#") of the name, empty parts kept
  const std::string name = m_path.getName();
  std::vector<std::string> list(1);
  for (char c : name)
    if (c == '#')
      list.emplace_back();
    else
      list.back() += c;
  if (list.size() >= 2) {
    // There's a layer id, otherwise the level is loaded in FLAT mode
    const std::string &layerStr = list.at(1);

#ifdef REF_LAYER_BY_NAME
#if (defined(x64) || defined(__LP64__))
    if (layerStr != "frames") {
      TPSDParser psdparser(m_path);
      m_layerId = psdparser.getLevelIdByName(layerNameBytes(layerStr));
    } else {
      m_layerId = 0;  // QString("frames").toInt()
    }
#endif
#else
    m_layerId = layerName.toInt();
#endif
  }
  m_psdreader = psdreader.release();
}

//------------------------------------------------

TLevelReaderPsd::~TLevelReaderPsd() { delete m_psdreader; }

//------------------------------------------------

void TLevelReaderPsd::load(TRasterImageP &rasP, int shrinkX, int shrinkY,
                           TRect region) {
  TThread::MutexLocker sl(&m_mutex);
  TRasterImageP img;
  m_psdreader->setShrink(shrinkX, shrinkY);
  m_psdreader->setRegion(region);
  m_psdreader->load(img, m_layerId);  // if layerId==0 load Merged
  rasP = img;
}

TLevelP TLevelReaderPsd::loadInfo() {
  // (it was new'd and never freed, known issue 81)
  std::unique_ptr<TPSDParser> psdparser(new TPSDParser(m_path));
  assert(m_layerId >= 0);
  int framesCount = psdparser->getFramesCount(m_layerId);
  TLevelP level;
  level->setName(psdparser->getLevelName(m_layerId));
  m_frameTable.clear();
  for (int i = 0; i < framesCount; i++) {
    TFrameId frame(i + 1);
    m_frameTable.insert(
        std::make_pair(frame, psdparser->getFrameId(m_layerId, i)));
    level->setFrame(frame, TImageP());
  }
  return level;
}

//------------------------------------------------

TLevelReader *TLevelReaderPsd::create(const TFilePath &f) {
  TLevelReaderPsd *reader = new TLevelReaderPsd(f);
  return reader;
}

//-----------------------------------------------------------
//  TImageReaderLayerPsd
//-----------------------------------------------------------

class TImageReaderLayerPsd final : public TImageReader {
public:
  TImageReaderLayerPsd(const TFilePath &, int layerId, TLevelReaderPsd *lr,
                       TImageInfo *info);
  ~TImageReaderLayerPsd() { m_lr->release(); }

private:
  // not implemented
  TImageReaderLayerPsd(const TImageReaderLayerPsd &);
  TImageReaderLayerPsd &operator=(const TImageReaderLayerPsd &src);

public:
  TImageP load() override;

  const TImageInfo *getImageInfo() const override { return m_info; }

private:
  TPSDReader *m_psdreader;
  TLevelReaderPsd *m_lr;
  TImageInfo *m_info;
  int m_layerId;
};

TImageReaderLayerPsd::TImageReaderLayerPsd(const TFilePath &path, int layerId,
                                           TLevelReaderPsd *lr,
                                           TImageInfo *info)
    : TImageReader(path), m_lr(lr), m_layerId(layerId), m_info(info) {
  m_lr->setLayerId(layerId);
  m_lr->addRef();
}

TImageP TImageReaderLayerPsd::load() {
  TRasterImageP rasP;
  m_lr->load(rasP, m_shrink, m_shrink, m_region);
  return TRasterImageP(rasP);
}

TImageReaderP TLevelReaderPsd::getFrameReader(TFrameId fid) {
  int layerId = m_frameTable[fid];
  TImageReaderLayerPsd *ir =
      new TImageReaderLayerPsd(m_path, layerId, this, m_info);
  return TImageReaderP(ir);
}

//------------------------------------------------------------------------------
//  TImageWriterPsd
//------------------------------------------------------------------------------

class TImageWriterPsd final : public TImageWriter {
  int m_layerId;

public:
  TImageWriterPsd(const TFilePath &, int frameIndex, TLevelWriterPsd *);
  ~TImageWriterPsd() { m_lwm->release(); }

private:
  // not implemented
  TImageWriterPsd(const TImageWriterPsd &);
  TImageWriterPsd &operator=(const TImageWriterPsd &src);

public:
  // not implemented
  void save(const TImageP &) override;

private:
  TLevelWriterPsd *m_lwm;
};

//-----------------------------------------------------------
//-----------------------------------------------------------
//        TImageWriterPsd
//-----------------------------------------------------------

TImageWriterPsd::TImageWriterPsd(const TFilePath &path, int layerId,
                                 TLevelWriterPsd *lwm)
    : TImageWriter(path), m_lwm(lwm), m_layerId(layerId) {
  m_lwm->addRef();
}

//-----------------------------------------------------------
void TImageWriterPsd::save(const TImageP &img) { m_lwm->save(img, m_layerId); }

//-----------------------------------------------------------

void TLevelWriterPsd::save(const TImageP &img, int frameIndex) {}

//-----------------------------------------------------------
//        TLevelWriterPsd
//-----------------------------------------------------------

TLevelWriterPsd::TLevelWriterPsd(const TFilePath &path, TPropertyGroup *winfo)
    : TLevelWriter(path, winfo) {}

//-----------------------------------------------------------

TLevelWriterPsd::~TLevelWriterPsd() {}

//-----------------------------------------------------------

TImageWriterP TLevelWriterPsd::getFrameWriter(TFrameId fid) {
  int layerId          = 0;
  TImageWriterPsd *iwm = new TImageWriterPsd(m_path, layerId, this);
  return TImageWriterP(iwm);
}

//------------------------------------------------------------------------------

// Qt's "SJIS" (JIS X 0201 and JIS X 0208) through Code Page 932,
// Microsoft's Shift-JIS, character by character, so that a layer is found
// by the same bytes with and without Qt: CP932 is the same but for the
// code points below, and its extensions (NEC's row 13, the IBM kanji, the
// user-defined area), which Qt does not have. '?' for a character it does
// not have, as QTextCodec. Compared with Qt's on every character of the
// BMP by test_psd_layer_names.cpp, where CP932 alone differed on 2341.
std::string psdLayerNameWithIconv(const std::string &utf8) {
  // where Qt's mapping is not CP932's
  static const struct {
    unsigned long code;
    const char *bytes;  // "" for '?'
  } kQtsOwn[] = {
      {0x00a2, "\x81\x91"}, {0x00a3, "\x81\x92"}, {0x00a5, "\x5c"},
      {0x00ac, "\x81\xca"}, {0x2016, "\x81\x61"}, {0x203e, "\x7e"},
      {0x2212, "\x81\x7c"}, {0x301c, "\x81\x60"}, {0xff02, "\x81\x68"},
      {0xff07, "\x81\x8d"}, {0xff0d, "\x81\x5d"}, {0x2225, ""},
      {0xffe0, ""},       {0xffe1, ""},       {0xffe2, ""},
      {0xfeff, ""}};  // a byte order mark inside the name
  // ::to_wstring drops a leading byte order mark, as QString::fromUtf8
  // does; the old code decoded the whole file name, so a layer's name kept
  // one, which QTextCodec makes a '?'
  std::string out;
  std::string rest = utf8;
  if (rest.compare(0, 3, "\xef\xbb\xbf") == 0) {
    out += '?';
    rest.erase(0, 3);
  }
  std::wstring wide = ::to_wstring(rest);
#ifndef _WIN32
  iconv_t cd = iconv_open("CP932", "UTF-32LE");
  if (cd == (iconv_t)-1) return utf8;
#endif
  for (wchar_t c : wide) {
    unsigned long code = (unsigned long)c;
    bool own           = false;
    for (const auto &q : kQtsOwn)
      if (q.code == code) {
        out += *q.bytes ? q.bytes : "?";
        own = true;
        break;
      }
    if (own) continue;
    std::string bytes;
#ifndef _WIN32
    unsigned char in[4] = {(unsigned char)(code & 0xff),
                           (unsigned char)((code >> 8) & 0xff),
                           (unsigned char)((code >> 16) & 0xff),
                           (unsigned char)((code >> 24) & 0xff)};
    char buf[8];
    char *inp = (char *)in, *outp = buf;
    size_t inLeft = 4, outLeft = sizeof buf;
    iconv(cd, nullptr, nullptr, nullptr, nullptr);
    if (iconv(cd, &inp, &inLeft, &outp, &outLeft) != (size_t)-1)
      bytes.assign(buf, outp - buf);
#else
    wchar_t w = c;
    char buf[8];
    BOOL defaulted = FALSE;
    int n = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, &w, 1, buf,
                                sizeof buf, nullptr, &defaulted);
    if (n > 0 && !defaulted) bytes.assign(buf, n);
#endif
    unsigned char lead = bytes.size() == 2 ? (unsigned char)bytes[0] : 0;
    if (bytes.empty() || lead == 0x87 || lead == 0xed || lead == 0xee ||
        (lead >= 0xf0 && lead <= 0xfc))
      out += '?';  // not in Qt's table
    else
      out += bytes;
  }
#ifndef _WIN32
  iconv_close(cd);
#endif
  return out;
}

