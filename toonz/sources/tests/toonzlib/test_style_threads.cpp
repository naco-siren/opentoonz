// Known issue 57, what was left: a texture style placed at random drew its
// numbers from one random sequence that render threads advanced at the same
// time, and the raster styles (airbrush, blend, no color) kept the picture
// of their icons in function-local rasters read and assigned unguarded.
// Both are now done under a lock; these tests draw them on eight threads at
// once, which ThreadSanitizer reported as races before.

#include <gtest/gtest.h>

#include "toonz/imagestyles.h"
#include "toonz/toonzscene.h"
#include "tcolorstyles.h"
#include "timage_io.h"
#include "toonzlib_test_env.h"
#include "traster.h"
#include "tfilepath.h"

#include <memory>
#include <thread>
#include <vector>

namespace {

template <class F>
void onEightThreads(F f) {
  std::vector<std::thread> threads;
  for (int i = 0; i < 8; ++i) threads.emplace_back(f, i);
  for (std::thread &t : threads) t.join();
}

}  // namespace

TEST(StyleThreads, ATexturePlacedAtRandomIsDrawnOnManyThreads) {
  TRaster32P texture(8, 8);
  texture->fill(TPixel32::Red);
  texture->pixels(0)[0] = TPixel32::Blue;
  const TFilePath file =
      nexttoonz_test::makeScratchDir("style_threads") + "texture.png";
  TImageWriter::save(file, texture);
  ToonzScene scene;  // decodes the custom texture's path
  TImageStyle::setCurrentScene(&scene);
  TTextureStyle style(texture, TFilePath("brick.png"));
  style.setParamValue(7, file);
  TImageStyle::setCurrentScene(nullptr);
  style.setParamValue(1, (int)TTextureParams::RANDOM);

  std::vector<int> blue(8, 0);
  onEightThreads([&](int i) {
    for (int k = 0; k < 20; ++k) {
      TRaster32P out(16, 16), in(16, 16);
      out->fill(TPixel32::White);  // the texture goes where this is opaque
      in->fill(TPixel32::Black);
      style.compute(TRasterStyleFx::Params(out, TPoint(), in, 1, 3));
      for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
          if (out->pixels(y)[x].b > 0) ++blue[i];
    }
  });
  // the texture is tiled wherever it is placed: a quarter of the 16 x 16
  // has the blue corner's pixel, 4 of them, 20 times
  for (int n : blue) EXPECT_EQ(4 * 20, n);
}

TEST(StyleThreads, TheIconsOfRasterStylesAreMadeOnManyThreads) {
  for (int tag : {1150, 1160, 1151}) {
    std::vector<std::unique_ptr<TColorStyle>> styles;
    for (int i = 0; i < 8; ++i) styles.emplace_back(TColorStyle::create(tag));
    ASSERT_TRUE(styles[0]) << tag;
    std::vector<TRaster32P> icons(8);
    onEightThreads([&](int i) { icons[i] = styles[i]->getIcon(TDimension(16, 16)); });
    for (const TRaster32P &icon : icons) {
      ASSERT_TRUE(icon) << tag;
      EXPECT_EQ(TDimension(16, 16), icon->getSize()) << tag;
    }
  }
}
