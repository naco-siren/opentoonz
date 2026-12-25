// The texts the format settings show, as the translator sees them (step 14
// of doc/nexttoonz_core_noqt.md, decision Q14-A). The writer properties of
// the image library and tnzcore translate their names when the application
// calls Tiio::updateFileWritersPropertiesTranslation() at startup. Step 14b
// moves them off tr(); the .ts files only keep matching if every text is
// still asked for with the same context and source, which a translator that
// records what it is asked shows. And what it answers has to end up as the
// names the settings panel shows.

#include <gtest/gtest.h>

#include "tiio.h"
#include "tproperty.h"

#include <QCoreApplication>
#include <QString>
#include <QTranslator>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

typedef std::set<std::pair<std::string, std::string>> Texts;

class RecordingTranslator final : public QTranslator {
public:
  mutable Texts asked;
  QString translate(const char *context, const char *source,
                    const char * /*disambiguation*/,
                    int /*n*/) const override {
    asked.insert({context, source});
    return marked(context, source);
  }
  bool isEmpty() const override { return false; }
  static QString marked(const std::string &context,
                        const std::string &source) {
    return QString::fromStdString("<" + context + "|" + source + ">");
  }
};

// The contexts of the image library's and tnzcore's writer properties
// (Q_DECLARE_TR_FUNCTIONS until 14b); the ffmpeg formats' are ffmpegio's.
const std::set<std::string> kContexts = {
    "AviWriterProperties", "BmpWriterProperties",    "ExrWriterProperties",
    "JpgWriterProperties", "PngWriterProperties",    "SgiWriterProperties",
    "SpriteWriterProperties", "SvgWriterProperties", "TgaWriterProperties",
    "TifWriterProperties",
};

// Every text of those contexts, as before step 14.
const Texts kExpected = {
#include "test_writer_properties_translation.inc"
};

}  // namespace

TEST(WriterPropertiesTranslation, TheContextsAndSourcesAreThoseOfTheTsFiles) {
  RecordingTranslator translator;
  ASSERT_TRUE(QCoreApplication::installTranslator(&translator));
  Tiio::updateFileWritersPropertiesTranslation();
  QCoreApplication::removeTranslator(&translator);

  Texts ours;
  for (const auto &t : translator.asked)
    if (kContexts.count(t.first)) ours.insert(t);
  if (std::getenv("NEXTTOONZ_PRINT_TEXTS"))
    for (const auto &t : ours)
      std::printf("    {\"%s\", \"%s\"},\n", t.first.c_str(),
                  t.second.c_str());

  Texts expected = kExpected;
#ifndef _WIN32
  // avi is written on Windows only
  for (auto it = expected.begin(); it != expected.end();)
    it = it->first == "AviWriterProperties" ? expected.erase(it) : ++it;
#endif
  for (const auto &t : expected)
    EXPECT_TRUE(ours.count(t)) << "not asked for: " << t.first << " | "
                               << t.second;
  for (const auto &t : ours)
    EXPECT_TRUE(expected.count(t)) << "asked for, not expected: " << t.first
                                   << " | " << t.second;

  // what the translator answered is what the properties show
  struct Shown {
    std::string ext, property, context, source;
  } shown[] = {
      {"png", "Alpha Channel", "PngWriterProperties", "Alpha Channel"},
      {"tif", "Byte Ordering", "TifWriterProperties", "Byte Ordering"},
      {"sgi", "RLE-Compressed", "SgiWriterProperties", "RLE-Compressed"},
      {"tga", "Compression", "TgaWriterProperties", "Compression"},
      {"exr", "Color Space Gamma", "ExrWriterProperties", "Color Space Gamma"},
      {"svg", "Stroke Mode", "SvgWriterProperties", "Stroke Mode"},
      {"spritesheet", "Trim Empty Space", "SpriteWriterProperties", "Trim Empty Space"},
      {"bmp", "Bits Per Pixel", "BmpWriterProperties", "Bits Per Pixel"},
      {"jpg", "Quality", "JpgWriterProperties", "Quality"},
  };
  // (translated again, recording, to read the names while they are marked)
  RecordingTranslator again;
  ASSERT_TRUE(QCoreApplication::installTranslator(&again));
  Tiio::updateFileWritersPropertiesTranslation();
  for (const Shown &s : shown) {
    SCOPED_TRACE(s.ext + " " + s.property);
    std::unique_ptr<TPropertyGroup> props(Tiio::makeWriterProperties(s.ext));
    ASSERT_TRUE(props);
    TProperty *p = props->getProperty(s.property);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->getQStringName(),
              RecordingTranslator::marked(s.context, s.source));
  }
  // an item of an enum: tif's orientation "Top Left"
  {
    std::unique_ptr<TPropertyGroup> props(Tiio::makeWriterProperties("tif"));
    TEnumProperty *orientation =
        dynamic_cast<TEnumProperty *>(props->getProperty("Orientation"));
    ASSERT_NE(orientation, nullptr);
    bool found = false;
    for (const TEnumProperty::Item &item : orientation->getItems())
      if (item.m_uiName == RecordingTranslator::marked("TifWriterProperties",
                                                     "Top Left")
                             .toStdWString())
        found = true;
    EXPECT_TRUE(found);
  }
  QCoreApplication::removeTranslator(&again);
  // back to the source texts, as the other tests expect
  Tiio::updateFileWritersPropertiesTranslation();
}
