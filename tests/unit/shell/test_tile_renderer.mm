// The picture that the graphics card puts together from the tiles
// (toonz/sources/appkit/nttilerenderer.h) is the one the processor does.

#import "nttilerenderer.h"

#include "shell_test_env.h"

#include <cstdlib>

using namespace shell_test;

namespace {

const int kSize = ViewerPicture::Tiles::c_size;

TRaster32P read(const NTTileRenderer &renderer, id<MTLCommandBuffer> commands,
                id<MTLTexture> from) {
  const TDimension size((int)from.width, (int)from.height);
  const size_t rowBytes = (size.lx * sizeof(TPixel32) + 255) & ~size_t(255);
  id<MTLBuffer> to      = [renderer.device() newBufferWithLength:rowBytes * size.ly
                                                         options:MTLResourceStorageModeShared];
  id<MTLBlitCommandEncoder> copy = [commands blitCommandEncoder];
  [copy copyFromTexture:from
                   sourceSlice:0
                   sourceLevel:0
                  sourceOrigin:MTLOriginMake(0, 0, 0)
                    sourceSize:MTLSizeMake(size.lx, size.ly, 1)
                      toBuffer:to
             destinationOffset:0
        destinationBytesPerRow:rowBytes
      destinationBytesPerImage:rowBytes * size.ly];
  [copy endEncoding];
  [commands commit];
  [commands waitUntilCompleted];
  TRaster32P ras(size);
  for (int y = 0; y < size.ly; ++y)  // the top row is a texture's first
    std::memcpy(ras->pixels(size.ly - 1 - y), (const char *)to.contents + y * rowBytes,
                size.lx * sizeof(TPixel32));
  return ras;
}

int farthest(const TRaster32P &a, const TRaster32P &b) {
  int most = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 &p = a->pixels(y)[x], &q = b->pixels(y)[x];
      most = std::max({most, std::abs(p.r - q.r), std::abs(p.g - q.g), std::abs(p.b - q.b)});
    }
  return most;
}

TRaster32P noise() {
  TRaster32P ras(kSize, kSize);
  for (int y = 0; y < kSize; ++y)
    for (int x = 0; x < kSize; ++x)
      ras->pixels(y)[x] = TPixel32(std::rand() % 256, std::rand() % 256, std::rand() % 256);
  return ras;
}

}  // namespace

class TileRendererTest : public ShellTest {
public:
  NTTileRenderer renderer;
  void SetUp() override {
    ShellTest::SetUp();
    if (!renderer.device()) GTEST_SKIP() << "no Metal here";
  }
  id<MTLTexture> target(const TDimension &size) {
    MTLTextureDescriptor *about =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:NTTileRenderer::kPixelFormat
                                                           width:size.lx
                                                          height:size.ly
                                                       mipmapped:NO];
    about.usage       = MTLTextureUsageRenderTarget;
    about.storageMode = MTLStorageModePrivate;
    return [renderer.device() newTextureWithDescriptor:about];
  }
};

TEST_F(TileRendererTest, PutsTogetherWhatTheProcessorDoes) {
  std::srand(1);
  TilesInMemory memory;
  for (int id = 1; id <= 7; ++id) {
    const TRaster32P tile = noise();
    renderer.make(id, tile);
    memory.make(id, tile);
  }
  // a part of one, before it was ever shown and after
  const TRect part(100, 3, 407, 500);
  id<MTLTexture> to = target(TDimension(700, 600));
  for (int time = 0; time < 2; ++time) {
    const TRaster32P other = noise();
    renderer.change(1, part, other);
    memory.change(1, part, other);

    typedef ShellViewport::Shown Shown;
    const std::vector<Shown> tiles = {{1, 0, TTranslation(33, -40), true},
                                      {2, 3, TTranslation(100, 70), true},
                                      {4, 5, TTranslation(-100, 200), true},
                                      {99, 0, TAffine(), true},  // there is none
                                      {6, 7, TTranslation(300, 90), true}};
    const TPixel32 background(10, 200, 77);
    const TRaster32P picture = read(renderer, renderer.draw(tiles, background, to), to);

    TRaster32P expected(picture->getSize());
    expected->fill(background);
    for (const Shown &shown : tiles)
      if (shown.id != 99) memory.put(expected, shown);
    // rounded once for each tile that lies over
    EXPECT_LE(farthest(picture, expected), 3);
    // and exactly where none does
    int differing = 0;
    for (int y = 0; y < 70; ++y)
      for (int x = 0; x < 700; ++x) differing += picture->pixels(y)[x] != expected->pixels(y)[x];
    EXPECT_EQ(differing, 0);
  }
  renderer.drop(1);
  const TRaster32P empty =
      read(renderer, renderer.draw({{1, 0, TAffine(), true}}, TPixel32::Red, to), to);
  EXPECT_EQ(empty->pixels(5)[5], TPixel32::Red);
}

// What a tool draws in contrast on a scene, and a stroke that is not done
TEST_F(TileRendererTest, ShowsTheCanvas) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  app.getCurrentTool()->setTool(T_Selection);
  viewport.draw();
  viewport.finish();
  id<MTLTexture> to = target(viewport.size());
  std::vector<ShellViewport::Shown> tiles;
  for (const ShellViewport::Shown &shown : viewport.shown()) {
    renderer.make(shown.id, window.tiles.tile(shown.id));
    if (shown.onWhite) renderer.make(shown.onWhite, window.tiles.tile(shown.onWhite));
    tiles.push_back(shown);
  }
  const TRaster32P shown = read(renderer, renderer.draw(tiles, viewport.background(), to), to);
  EXPECT_LE(farthest(shown, picture()), 1);
}
