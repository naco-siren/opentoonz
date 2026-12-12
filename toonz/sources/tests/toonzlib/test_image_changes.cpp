// The image change notifications (toonz/imagechanges.h, step 17.1d of
// doc/nexttoonz_core_noqt.md, decision Q17.1-E): where toonzlib dropped
// Plastic textures itself (texture_utils) it now notifies, at the same
// points, on the calling thread, before the call returns. The interface's
// OpenGL library drops the textures then (textureutils.cpp, toonzglview).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "trasterimage.h"
#include "toonz/imagechanges.h"
#include "toonz/imagemanager.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

class Recorder final : public ImageChanges::Listener {
public:
  std::vector<std::string> events;
  std::vector<std::thread::id> threads;
  void onLevelFrameChanged(const TXshSimpleLevel *level,
                           const TFrameId &fid) override {
    events.push_back("frame " + std::to_string(fid.getNumber()));
    threads.push_back(std::this_thread::get_id());
  }
  void onXsheetChanged(const TXsheet *xsheet) override {
    events.push_back("xsheet");
    threads.push_back(std::this_thread::get_id());
  }
};

}  // namespace

TEST(ImageChanges, AreNotifiedWhereTexturesWereDropped) {
  Recorder recorder;
  ImageChanges::addListener(&recorder);

  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TXshSimpleLevelP level = new TXshSimpleLevel(L"changes");
  level->setScene(scene.get());
  level->setType(OVL_XSHLEVEL);
  for (int f = 1; f <= 3; ++f)
    level->setFrame(TFrameId(f), new TRasterImage(TRaster32P(8, 8)));

  std::vector<std::string> expected;
  level->getFrame(TFrameId(1), ImageManager::none);  // reading: nothing
  level->getFrame(TFrameId(2), ImageManager::toBeModified);
  expected.push_back("frame 2");
  level->eraseFrame(TFrameId(3));
  expected.push_back("frame 3");
  level->clearFrames();
  expected.push_back("frame 1");
  expected.push_back("frame 2");
  {
    std::unique_ptr<TXsheet> xsh(new TXsheet());
    TXsheetHandleCore handle;
    handle.setXsheet(xsh.get());  // the handle's xsheet is to be edited
    expected.push_back("xsheet");
    handle.setXsheet(nullptr);
  }  // the xsheet goes
  expected.push_back("xsheet");

  ImageChanges::removeListener(&recorder);
  EXPECT_EQ(recorder.events, expected);
  for (const std::thread::id &t : recorder.threads)
    EXPECT_EQ(t, std::this_thread::get_id());

  // removed: no more
  level->getFrame(TFrameId(1), ImageManager::toBeModified);
  EXPECT_EQ(recorder.events.size(), expected.size());
}
