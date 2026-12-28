#import "nttilerenderer.h"

#include <simd/simd.h>

#include <algorithm>
#include <cstring>

namespace {

const int kSize = ViewerPicture::Tiles::c_size;

// Compiled when the program starts, so that no build needs Metal's tools
NSString *const kShaders = @R"(
#include <metal_stdlib>
using namespace metal;

struct Tile {
  float4 across;  // from the tile's pixels to the target's (-1 to 1): the
  float4 up;      // columns of the matrix, in xy
  float2 corner;
  int isMoved;
};
struct Vertex {
  float4 at [[position]];
  float2 pixel;
  int isMoved [[flat]];
};

vertex Vertex place(uint corner [[vertex_id]], uint which [[instance_id]],
                    const device Tile *tiles [[buffer(0)]],
                    constant float &size [[buffer(1)]]) {
  const device Tile &tile = tiles[which];
  const float2 p = size * float2(corner & 1, corner >> 1);
  return {float4(tile.across.xy * p.x + tile.up.xy * p.y + tile.corner, 0, 1), p, tile.isMoved};
}

fragment float4 pixel(Vertex in [[stage_in]], texture2d<float> tile [[texture(0)]]) {
  constexpr sampler linear(coord::pixel, address::clamp_to_edge, filter::linear);
  constexpr sampler nearest(coord::pixel, address::clamp_to_edge, filter::nearest);
  return in.isMoved ? tile.sample(nearest, in.pixel) : tile.sample(linear, in.pixel);
}

// What a tool draws: from black to white, by what is below
struct OnBoth {
  float4 black [[color(0), index(0)]];
  float4 white [[color(0), index(1)]];
};
fragment OnBoth drawn(Vertex in [[stage_in]], texture2d<float> black [[texture(0)]],
                      texture2d<float> white [[texture(1)]]) {
  constexpr sampler nearest(coord::pixel, address::clamp_to_edge, filter::nearest);
  return {black.sample(nearest, in.pixel), white.sample(nearest, in.pixel)};
}
)";

struct Tile {
  simd_float4 across, up;
  simd_float2 corner;
  int isMoved;
};

}  // namespace

NTTileRenderer::NTTileRenderer() {
  m_device = MTLCreateSystemDefaultDevice();
  if (!m_device) return;
  m_queue                = [m_device newCommandQueue];
  NSError *error         = nil;
  id<MTLLibrary> library = [m_device newLibraryWithSource:kShaders options:nil error:&error];
  if (!library) NSLog(@"The canvas's shaders: %@", error);
  for (const bool isTool : {false, true}) {
    MTLRenderPipelineDescriptor *about = [[MTLRenderPipelineDescriptor alloc] init];
    about.vertexFunction               = [library newFunctionWithName:@"place"];
    about.fragmentFunction             = [library newFunctionWithName:isTool ? @"drawn" : @"pixel"];
    MTLRenderPipelineColorAttachmentDescriptor *color = about.colorAttachments[0];
    color.pixelFormat                                 = kPixelFormat;
    if (isTool) {
      color.blendingEnabled             = YES;
      color.sourceRGBBlendFactor        = MTLBlendFactorOneMinusDestinationColor;
      color.destinationRGBBlendFactor   = MTLBlendFactorSource1Color;
      color.sourceAlphaBlendFactor      = MTLBlendFactorZero;
      color.destinationAlphaBlendFactor = MTLBlendFactorOne;
    }
    const id<MTLRenderPipelineState> pipeline =
        library ? [m_device newRenderPipelineStateWithDescriptor:about error:&error] : nil;
    if (library && !pipeline) NSLog(@"The canvas's pipelines: %@", error);
    (isTool ? m_forTool : m_forScene) = pipeline;
  }
}

NTTileRenderer::~NTTileRenderer() {}

// (A texture and a buffer stay until the commands that use them are done:
// the command buffer holds on to them.)

// (Asked for when one is needed, and not by a completed handler: TSan does not
// see how Metal hands a block on to another thread.)
id<MTLBuffer> NTTileRenderer::spareBuffer(size_t bytes) {
  {
    std::lock_guard<std::mutex> lock(m_handedMutex);
    const auto done = std::find_if(m_handed.begin(), m_handed.end(), [](const Handed &handed) {
      return handed.copy.status >= MTLCommandBufferStatusCompleted;
    });
    if (done != m_handed.end()) {
      const id<MTLBuffer> buffer = done->pixels;
      m_handed.erase(done);
      return buffer;
    }
  }
  return [m_device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
}

// The graphics card copies the pixels to where it wants them, before it draws
// whatever is committed later. Written there by the processor (replaceRegion:)
// it took these threads three times as long, and the next picture some
// milliseconds more to be shown.
void NTTileRenderer::make(int number, const TRaster32P &pixels) {
  @autoreleasepool {
    MTLTextureDescriptor *about =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:kPixelFormat
                                                           width:kSize
                                                          height:kSize
                                                       mipmapped:NO];
    about.usage               = MTLTextureUsageShaderRead;
    about.storageMode         = MTLStorageModePrivate;
    const id<MTLTexture> tile = [m_device newTextureWithDescriptor:about];

    const size_t row = kSize * sizeof(TPixel32);
    const id<MTLBuffer> buffer = spareBuffer(row * kSize);
    if (tile && buffer) {
      // its first row is the bottom one, as the raster's
      char *to = (char *)buffer.contents;
      pixels->lock();
      for (int y = 0; y < kSize; ++y) std::memcpy(to + y * row, pixels->pixels(y), row);
      pixels->unlock();
      const id<MTLCommandBuffer> commands  = [m_queue commandBuffer];
      const id<MTLBlitCommandEncoder> copy = [commands blitCommandEncoder];
      [copy copyFromBuffer:buffer
                 sourceOffset:0
            sourceBytesPerRow:row
          sourceBytesPerImage:row * kSize
                   sourceSize:MTLSizeMake(kSize, kSize, 1)
                    toTexture:tile
             destinationSlice:0
             destinationLevel:0
            destinationOrigin:MTLOriginMake(0, 0, 0)];
      [copy endEncoding];
      [commands commit];
      std::lock_guard<std::mutex> lock(m_handedMutex);
      if (m_handed.size() >= kMostHanded) m_handed.erase(m_handed.begin());
      m_handed.push_back({commands, buffer});
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_tiles[number] = tile;
  }
}

// It may be on its way to the screen: the graphics card changes it, in its
// turn
void NTTileRenderer::change(int number, const TRect &where, const TRaster32P &pixels) {
  if (where.isEmpty()) return;
  Change change;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    change.tile = m_tiles[number];
  }
  const size_t width = where.getLx() * sizeof(TPixel32);
  change.rowBytes    = (width + 255) & ~size_t(255);
  change.where       = where;
  change.pixels      = [m_device newBufferWithLength:change.rowBytes * where.getLy()
                                             options:MTLResourceStorageModeShared];
  if (!change.tile || !change.pixels) return;
  char *to = (char *)change.pixels.contents;
  pixels->lock();
  for (int y = where.y0; y <= where.y1; ++y, to += change.rowBytes)
    std::memcpy(to, pixels->pixels(y) + where.x0, width);
  pixels->unlock();
  m_changes.push_back(change);
}

void NTTileRenderer::drop(int number) {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_tiles.erase(number);
}

bool NTTileRenderer::isNew(const std::vector<ShellViewport::Shown> &tiles,
                           TPixel32 background) const {
  // (the pixels of a tile are other ones only by m_changes)
  return !m_changes.empty() || background != m_lastBackground || tiles.size() != m_last.size() ||
         !std::equal(tiles.begin(), tiles.end(), m_last.begin(),
                     [](const ShellViewport::Shown &a, const ShellViewport::Shown &b) {
                       return a.id == b.id && a.onWhite == b.onWhite && a.aff == b.aff &&
                              a.isMoved == b.isMoved;
                     });
}

id<MTLCommandBuffer> NTTileRenderer::draw(const std::vector<ShellViewport::Shown> &tiles,
                                          TPixel32 background, id<MTLTexture> to) {
  m_last                              = tiles;
  m_lastBackground                    = background;
  const id<MTLCommandBuffer> commands = [m_queue commandBuffer];
  if (!m_changes.empty()) {
    const id<MTLBlitCommandEncoder> copy = [commands blitCommandEncoder];
    for (const Change &change : m_changes)
      [copy copyFromBuffer:change.pixels
                 sourceOffset:0
            sourceBytesPerRow:change.rowBytes
          sourceBytesPerImage:change.rowBytes * change.where.getLy()
                   sourceSize:MTLSizeMake(change.where.getLx(), change.where.getLy(), 1)
                    toTexture:change.tile
             destinationSlice:0
             destinationLevel:0
            destinationOrigin:MTLOriginMake(change.where.x0, change.where.y0, 0)];
    [copy endEncoding];
    m_changes.clear();
  }

  MTLRenderPassDescriptor *pass        = [MTLRenderPassDescriptor renderPassDescriptor];
  pass.colorAttachments[0].texture     = to;
  pass.colorAttachments[0].loadAction  = MTLLoadActionClear;
  pass.colorAttachments[0].storeAction = MTLStoreActionStore;
  pass.colorAttachments[0].clearColor =
      MTLClearColorMake(background.r / 255., background.g / 255., background.b / 255., 1);
  const id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
  const id<MTLBuffer> places = tiles.empty()
                                   ? nil
                                   : [m_device newBufferWithLength:tiles.size() * sizeof(Tile)
                                                           options:MTLResourceStorageModeShared];
  if (places && m_forScene && m_forTool) {
    const double x = 2. / to.width, y = 2. / to.height;
    Tile *place      = (Tile *)places.contents;
    const float size = kSize;
    id<MTLRenderPipelineState> now;
    const auto find = [&](int number) {
      const auto tile = m_tiles.find(number);
      return tile == m_tiles.end() ? nil : tile->second;
    };
    [encoder setVertexBuffer:places offset:0 atIndex:0];
    [encoder setVertexBytes:&size length:sizeof(size) atIndex:1];
    std::lock_guard<std::mutex> lock(m_mutex);
    for (size_t i = 0; i < tiles.size(); ++i) {
      const TAffine &a          = tiles[i].aff;
      place[i].across           = {float(x * a.a11), float(y * a.a21), 0, 0};
      place[i].up               = {float(x * a.a12), float(y * a.a22), 0, 0};
      place[i].corner           = {float(x * a.a13 - 1), float(y * a.a23 - 1)};
      place[i].isMoved          = tiles[i].isMoved;
      const bool isTool         = tiles[i].onWhite != 0;
      const id<MTLTexture> tile = find(tiles[i].id), white = find(tiles[i].onWhite);
      if (!tile || (isTool && !white)) continue;
      const id<MTLRenderPipelineState> pipeline = isTool ? m_forTool : m_forScene;
      if (now != pipeline) [encoder setRenderPipelineState:now = pipeline];
      [encoder setFragmentTexture:tile atIndex:0];
      if (isTool) [encoder setFragmentTexture:white atIndex:1];
      [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip
                  vertexStart:0
                  vertexCount:4
                instanceCount:1
                 baseInstance:i];
    }
  }
  [encoder endEncoding];
  return commands;
}
