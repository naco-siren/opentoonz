// Messages from the core to the user (tmessage.h, step 13c of
// doc/nexttoonz_core_noqt.md): what the default sink writes, the arguments,
// and the one place the sink is set.

#include <gtest/gtest.h>

#include "tmessage.h"

#include <string>
#include <vector>

namespace {

std::vector<TMessage> g_seen;
void keep(const TMessage &m) { g_seen.push_back(m); }

}  // namespace

TEST(TMessage, ArgumentsGoIntoTheirPlaces) {
  TMessage m(TMessage::Warning,
             TTranslatableText("QObject", "Failed to delete file: %1\n%2"),
             {messageArg("a.png"), messageArg("busy")});
  EXPECT_EQ(messagePlainText(m), "Failed to delete file: a.png\nbusy");
}

TEST(TMessage, AMissingArgumentLeavesItsMarker) {
  TMessage m(TMessage::Info, TTranslatableText::untranslated("%1 and %2 of 100%"),
             {messageArg("one")});
  EXPECT_EQ(messagePlainText(m), "one and %2 of 100%");
}

TEST(TMessage, PiecesOfAJoinedMessageKeepTheirTexts) {
  // a translated piece joined to a path: "%1\n%2"
  TMessage m(TMessage::Warning, TTranslatableText::untranslated("%1\n%2"),
             {messageArg("/x/p.tpl"),
              TTranslatableText("QObject", "Failed to save palette.")});
  EXPECT_EQ(messagePlainText(m), "/x/p.tpl\nFailed to save palette.");
  EXPECT_TRUE(m.args[1].translate);
  EXPECT_FALSE(m.args[0].translate);
}

TEST(TMessage, TheSinkIsSetInOnePlace) {
  g_seen.clear();
  TMessageSink before = setMessageSink(&keep);
  ASSERT_NE(before, nullptr);  // the default, standard error
  reportWarning(TTranslatableText::untranslated("x %1"), {messageArg("y")});
  reportError(TTranslatableText("QObject", "Can't undo move palette"));
  ASSERT_EQ(g_seen.size(), 2u);
  EXPECT_EQ(g_seen[0].level, TMessage::Warning);
  EXPECT_EQ(messagePlainText(g_seen[0]), "x y");
  EXPECT_EQ(g_seen[1].level, TMessage::Error);
  EXPECT_EQ(g_seen[1].text.context, "QObject");
  EXPECT_EQ(setMessageSink(nullptr), &keep);
  EXPECT_EQ(setMessageSink(nullptr), before);
}

TEST(TMessage, TheDefaultWritesToStandardError) {
  testing::internal::CaptureStderr();
  reportInfo(TTranslatableText::untranslated("hello %1"), {messageArg("ü")});
  std::string err = testing::internal::GetCapturedStderr();
  EXPECT_EQ(err, "Info: hello \xC3\xBC\n");
}
