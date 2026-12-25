// TMsgCore as the core's message sink (step 13c of
// doc/nexttoonz_core_noqt.md): what the core reports (tmessage.h) reaches
// TMsgCore as DVGui::warning and the like did before, translated, with the
// arguments in place.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tmessage.h"
#include "tmsgcore.h"

#include <QString>

#include <vector>

namespace {

struct Received {
  int type;
  QString text;
};

}  // namespace

TEST(TMsgCoreSink, TheCoreMessagesReachTMsgCore) {
  std::vector<Received> got;
  QMetaObject::Connection c = QObject::connect(
      TMsgCore::instance(), &TMsgCore::sendMessage,
      [&got](int type, const QString &text) { got.push_back({type, text}); });
  TMessageSink before = setMessageSink(nullptr);
  TMsgCore::installAsMessageSink();

  // a translated piece and a name, as studiopalettecmd.cpp reports them (no
  // translator is loaded here, so the source text comes out)
  reportError(TTranslatableText::untranslated("%1 : %2"),
              {TTranslatableText("QObject", "Can't undo move palette"),
               messageArg("p.tpl")});
  reportWarning(TTranslatableText("QObject", "Failed to delete file: %1\n%2"),
                {messageArg("a.png"), messageArg("busy")});
  reportInfo(TTranslatableText::untranslated("log"));

  setMessageSink(before);
  QObject::disconnect(c);

  ASSERT_EQ(got.size(), 3u);
  EXPECT_EQ(got[0].type, DVGui::CRITICAL);
  EXPECT_EQ(got[0].text, QString("Can't undo move palette : p.tpl"));
  EXPECT_EQ(got[1].type, DVGui::WARNING);
  EXPECT_EQ(got[1].text, QString("Failed to delete file: a.png\nbusy"));
  EXPECT_EQ(got[2].type, DVGui::INFORMATION);
  EXPECT_EQ(got[2].text, QString("log"));
}
