// The layer names of psd files through Qt's codec, in the build with Qt
// only (tiio_psd.cpp, decision Q14-C of doc/nexttoonz_core_noqt.md): what
// TLevelReaderPsd did before step 14c, with Preferences' layer name
// encoding, which is always "SJIS".

#include <QByteArray>
#include <QString>
#include <QTextCodec>

#include <string>

std::string psdLayerNameWithQt(const std::string &utf8, const char *encoding) {
  QTextCodec *codec = QTextCodec::codecForName(encoding);
  return codec->fromUnicode(QString::fromStdString(utf8)).toStdString();
}
