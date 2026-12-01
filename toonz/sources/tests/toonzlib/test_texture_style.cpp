// Known issue 51, fixed in step 11e of doc/nexttoonz_core_noqt.md: a
// texture style whose texture is the project's (a custom texture,
// +extras/...) needs the current scene to decode its path; without one it
// dereferenced a null pointer (an assertion in debug builds). Now the
// texture is unreadable, as when its file is missing: a blank 128 x 128.

#include <gtest/gtest.h>

#include "toonz/imagestyles.h"
#include "toonz/toonzscene.h"
#include "traster.h"
#include "tfilepath.h"

namespace {

// no current scene during the test, and the one there was afterwards
struct NoCurrentScene {
  NoCurrentScene() { TImageStyle::setCurrentScene(nullptr); }
  ~NoCurrentScene() { TImageStyle::setCurrentScene(nullptr); }
};

bool isBlank128(const TRasterP &ras) {
  TRaster32P r = ras;
  if (!r || r->getLx() != 128 || r->getLy() != 128) return false;
  r->lock();
  bool blank = true;
  for (int y = 0; y < 128 && blank; ++y)
    for (int x = 0; x < 128 && blank; ++x)
      if (r->pixels(y)[x] != TPixel32::Transparent) blank = false;
  r->unlock();
  return blank;
}

}  // namespace

TEST(TextureStyleWithoutAScene, ACustomTextureIsUnreadable) {
  NoCurrentScene none;
  TRaster32P small(8, 8);
  small->fill(TPixel32::Red);
  TTextureStyle style(small, TFilePath("brick.png"));  // a library texture
  // a custom texture: the path has a folder (it crashed here)
  style.setParamValue(7, TFilePath("+extras/texture_seq..png"));
  EXPECT_TRUE(isBlank128(style.getTexture()));

  // and when a render draws it (loadTextureRasterWithFrame)
  TRaster32P out(16, 16), in(16, 16);
  out->clear();
  in->fill(TPixel32::Black);
  TRasterStyleFx::Params params(out, TPoint(), in, 1, 3);
  style.compute(params);  // no crash; what it draws is the blank texture's
  SUCCEED();
}

// Found with the engine's test of known issue 51: a custom texture that is
// an image sequence none of whose files is there took the first frame of
// the empty level (an end iterator) and looped for ever; now unreadable.
TEST(TextureStyleWithoutAScene, AMissingImageSequenceIsUnreadable) {
  ToonzScene scene;
  TImageStyle::setCurrentScene(&scene);
  TRaster32P small(8, 8);
  small->fill(TPixel32::Red);
  TTextureStyle style(small, TFilePath("brick.png"));
  style.setParamValue(
      7, TFilePath("/nexttoonz/no/such/folder/texture_seq..png"));
  EXPECT_TRUE(isBlank128(style.getTexture()));
  TRaster32P out(16, 16), in(16, 16);
  out->clear();
  in->fill(TPixel32::Black);
  style.compute(TRasterStyleFx::Params(out, TPoint(), in, 1, 3));
  TImageStyle::setCurrentScene(nullptr);
}
