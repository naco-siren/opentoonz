// What showing a picture made on the CPU costs at least: a copy into memory
// the GPU sees, and the GPU's copy into a texture of its own.

#import <Metal/Metal.h>

#include <chrono>
#include <cstring>

double presentToGpu(const void *pixels, int width, int height, int bytesPerRow) {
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
  std::memcpy(buffer.contents, pixels, length);
  id<MTLCommandBuffer> commands     = [queue commandBuffer];
  id<MTLBlitCommandEncoder> encoder = [commands blitCommandEncoder];
  [encoder copyFromBuffer:buffer
             sourceOffset:0
        sourceBytesPerRow:bytesPerRow
      sourceBytesPerImage:length
               sourceSize:MTLSizeMake(width, height, 1)
                toTexture:texture
         destinationSlice:0
         destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
  [encoder endEncoding];
  [commands commit];
  [commands waitUntilCompleted];
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}
