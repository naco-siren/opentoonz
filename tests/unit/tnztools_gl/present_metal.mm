// What showing a picture made on the CPU costs at least: a copy into memory
// the GPU sees, and the GPU's copy into a texture of its own.

#import <Metal/Metal.h>

#include <chrono>
#include <cstring>

double presentPartToGpu(const void *pixels, int width, int height, int bytesPerRow, int x, int y,
                        int w, int h) {
  static id<MTLDevice> device = MTLCreateSystemDefaultDevice();
  if (!device) return -1;
  static id<MTLCommandQueue> queue = [device newCommandQueue];
  static id<MTLTexture> texture;
  static id<MTLBuffer> buffer;
  const NSUInteger length = (NSUInteger)bytesPerRow * height;
  if (!texture || texture.width != (NSUInteger)width || buffer.length < length) {
    MTLTextureDescriptor *d =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                           width:width
                                                          height:height
                                                       mipmapped:NO];
    d.storageMode = MTLStorageModePrivate;
    texture       = [device newTextureWithDescriptor:d];
    buffer        = [device newBufferWithLength:length options:MTLResourceStorageModeShared];
  }
  const auto t = std::chrono::steady_clock::now();
  const NSUInteger first = (NSUInteger)bytesPerRow * y + 4 * x;
  if (w == width)
    std::memcpy((char *)buffer.contents + first, (const char *)pixels + first,
                (NSUInteger)bytesPerRow * h);
  else
    for (NSUInteger row = 0; row < (NSUInteger)h; ++row)
      std::memcpy((char *)buffer.contents + first + row * bytesPerRow,
                  (const char *)pixels + first + row * bytesPerRow, 4 * w);
  id<MTLCommandBuffer> commands     = [queue commandBuffer];
  id<MTLBlitCommandEncoder> encoder = [commands blitCommandEncoder];
  [encoder copyFromBuffer:buffer
             sourceOffset:first
        sourceBytesPerRow:bytesPerRow
      sourceBytesPerImage:(NSUInteger)bytesPerRow * h
               sourceSize:MTLSizeMake(w, h, 1)
                toTexture:texture
         destinationSlice:0
         destinationLevel:0
        destinationOrigin:MTLOriginMake(x, y, 0)];
  [encoder endEncoding];
  [commands commit];
  [commands waitUntilCompleted];
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

double presentToGpu(const void *pixels, int width, int height, int bytesPerRow) {
  return presentPartToGpu(pixels, width, height, bytesPerRow, 0, 0, width, height);
}
