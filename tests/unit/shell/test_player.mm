// The clock of the AppKit shell's playback (toonz/sources/appkit, NTPlayer):
// when it goes on, what it waits for and when it is asleep. The time is the
// test's; which frame is due then is ShellPlayback's to say
// (test_shell_playback.cpp).

#include "shell_test_env.h"

#import "ntplayer.h"

#include "toonz/levelset.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"
#include "tsound_io.h"
#include "toutputproperties.h"

#include <memory>
#include <vector>

@interface NTTestCanvas : NSObject <NTPlayerCanvas>
@property(nonatomic) BOOL isUpToDate, isSeen;
@end
@implementation NTTestCanvas
@end

@interface NTTestTime : NSObject <NTPlayerTime>
@property(nonatomic) double now;
@property(nonatomic) double at;  // it wakes
@property(nonatomic, copy) dispatch_block_t then;
@property(nonatomic) int calls;
@end
@implementation NTTestTime
- (void)wakeIn:(double)seconds then:(dispatch_block_t)then {
  self.at   = self.now + seconds;
  self.then = then;
}
- (void)sleep {
  self.then = nil;
}
- (void)goTo:(double)time {
  while (self.then && self.at <= time) {
    const dispatch_block_t then = self.then;
    self.then                   = nil;
    // (a clock is never exactly on time, and always moves on)
    self.now = std::max(self.now, self.at) + 1e-7;
    ++self.calls;
    then();
  }
  self.now = std::max(self.now, time);
}
@end

using namespace shell_test;

namespace {

typedef ShellPlayback::How How;

class PlayerTest : public ShellTest {
public:
  std::unique_ptr<ShellPlayback> playback;
  NTTestCanvas *canvas;
  NTTestTime *time;
  NTPlayer *player;
  std::vector<int> rows;  // gone to
  int last     = 0;
  int listener = 0;

  // twenty frames, ten in a second
  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    Preferences::instance()->setValue(rewindAfterPlayback, true);
    ToonzScene *scene = app.getCurrentScene()->getScene();
    TXshLevel *level  = scene->createNewLevel(PLI_XSHLEVEL, L"long");
    TXsheet *xsheet   = scene->getXsheet();
    for (int row = 0; row < 20; ++row) xsheet->setCell(row, 0, TXshCell(level, TFrameId(1)));
    xsheet->updateFrameCount();
    scene->getProperties()->getOutputProperties()->setFrameRate(10);
    app.getCurrentXsheet()->notifyXsheetChanged();
    app.getCurrentScene()->notifySceneChanged();
    app.getCurrentFrame()->setFrame(0);

    playback.reset(new ShellPlayback(app, [] {}));
    canvas            = [[NTTestCanvas alloc] init];
    canvas.isUpToDate = canvas.isSeen = YES;
    time                              = [[NTTestTime alloc] init];
    time.now                          = 1000;
    player                            = [[NTPlayer alloc] initWithCanvas:canvas time:time];
    player.playback                   = playback.get();
    listener = app.getCurrentFrame()->addListener([this](TFrameHandleCore::Event) {
      const int row = app.getCurrentFrame()->getFrame();
      if (row != last) rows.push_back(last = row);
    });
  }
  void TearDown() override {
    app.getCurrentFrame()->removeListener(listener);
    player.playback = nullptr;
    player          = nil;
    playback.reset();
    ShellTest::TearDown();
  }
  bool isAsleep() const { return !time.then; }
};

TEST_F(PlayerTest, GoesOnWhenAFrameIsDue) {
  [player play:How::Loop];
  EXPECT_TRUE(player.isPlaying);
  [time goTo:1000.05];
  EXPECT_EQ(std::vector<int>(), rows);
  [time goTo:1000.45];
  EXPECT_EQ((std::vector<int>{1, 2, 3, 4}), rows);
  // and does not look all the time whether one is
  EXPECT_GE(10, time.calls);
}

// By the sound's clock: nothing goes on before it is heard, nor when it stands
// still
TEST_F(PlayerTest, GoesByTheSoundWhileThereIsOne) {
  class Output final : public ShellSoundOutput {
  public:
    double all = 0;
    int plays = 0, stops = 0;
    void play(const ShellSoundTake &) override { ++plays; }
    void change(const ShellSoundTake &) override {}
    void stop() override { ++stops; }
    double heard(double) const override { return all; }
  };
  const TFilePath path = scratch() + "player.wav";
  TSoundTrackP track   = TSoundTrack::create(8000, 16, 1, 16000, TSound::INT);
  track->blank(0, 15999);
  TSoundTrackWriter::save(path, track);
  TXshSoundLevelP level = new TXshSoundLevel(L"sound");
  level->setFrameRate(10);
  level->loadSoundTrack(path);
  TXshSoundColumn *column = new TXshSoundColumn;
  xsheet()->insertColumn(1, column);
  for (int f = 0; f < 20; ++f) column->setCell(f, TXshCell(level.getPointer(), TFrameId(f)));
  app.getCurrentXsheet()->notifyXsheetSoundChanged();

  Output *output = new Output;
  ShellSound sound(app, *playback, std::unique_ptr<ShellSoundOutput>(output));
  sound.time(time.now);
  player.sound = &sound;
  [player play:How::Loop];
  sound.finish();
  [time goTo:1000.4];
  EXPECT_EQ(1, output->plays);
  EXPECT_EQ(std::vector<int>(), rows);
  output->all = 0.15;
  [time goTo:1000.45];
  EXPECT_EQ((std::vector<int>{1}), rows);
  [time goTo:1000.9];
  EXPECT_EQ((std::vector<int>{1}), rows);
  output->all = 0.42;
  [time goTo:1001];
  EXPECT_EQ((std::vector<int>{1, 4}), rows);
  [player stop];
  EXPECT_EQ(1, output->stops);
  EXPECT_TRUE(isAsleep());
  player.sound = nullptr;
}

TEST_F(PlayerTest, WaitsForTheCanvasAndLeavesOutWhatIsLate) {
  [player play:How::Loop];
  [time goTo:1000.15];
  EXPECT_EQ((std::vector<int>{1}), rows);
  canvas.isUpToDate = NO;
  [time goTo:1000.53];
  EXPECT_EQ((std::vector<int>{1}), rows);
  EXPECT_FALSE(isAsleep());
  canvas.isUpToDate = YES;
  [time goTo:1000.55];
  EXPECT_EQ((std::vector<int>{1, 5}), rows);
  // on time again
  [time goTo:1000.75];
  EXPECT_EQ((std::vector<int>{1, 5, 6, 7}), rows);
}

TEST_F(PlayerTest, DoesNotWaitForACanvasThatNobodySees) {
  canvas.isUpToDate = canvas.isSeen = NO;
  [player play:How::Loop];
  [time goTo:1000.35];
  EXPECT_EQ((std::vector<int>{1, 2, 3}), rows);
  // but does as soon as it is seen
  canvas.isSeen = YES;
  [time goTo:1000.75];
  EXPECT_EQ((std::vector<int>{1, 2, 3}), rows);
}

TEST_F(PlayerTest, SleepsWhenItDoesNotPlay) {
  EXPECT_TRUE(isAsleep());
  // to the end, and back
  [player play:How::Once];
  [time goTo:1003];
  EXPECT_FALSE(player.isPlaying);
  EXPECT_TRUE(isAsleep());
  ASSERT_EQ(20u, rows.size());
  EXPECT_EQ(19, rows[18]);
  EXPECT_EQ(0, rows[19]);

  // by hand
  rows.clear();
  [player play:How::Loop];
  EXPECT_FALSE(isAsleep());
  [player stop];
  EXPECT_TRUE(isAsleep());
  [player play:How::Loop];
  [player play:How::Once];
  EXPECT_FALSE(player.isPlaying);
  EXPECT_TRUE(isAsleep());

  // by somebody else, which it finds out
  [player play:How::Loop];
  playback->stop();
  [time goTo:1004];
  EXPECT_TRUE(isAsleep());
  EXPECT_EQ(std::vector<int>(), rows);

  // without anything to play
  [player play:How::Loop];
  player.playback = nullptr;
  EXPECT_FALSE(playback->isPlaying());
  EXPECT_TRUE(isAsleep());
  [player play:How::Loop];
  EXPECT_FALSE(player.isPlaying);
  EXPECT_TRUE(isAsleep());
}

TEST_F(PlayerTest, IsNotKeptByItsClock) {
  [player play:How::Loop];
  NTPlayer *__weak gone = player;
  @autoreleasepool {
    player = nil;
  }
  EXPECT_EQ(nil, gone);
  EXPECT_TRUE(isAsleep());
  playback->stop();
}

}  // namespace
