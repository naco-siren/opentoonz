#import "ntpicture.h"

static NSColorSpace *spaceOf(NSWindow *window) {
  NSColorSpace *space = window.colorSpace;
  return space.colorSpaceModel == NSColorSpaceModelRGB ? space : NSColorSpace.sRGBColorSpace;
}

NSImage *ntPicture(const TRaster32P &pixels, NSSize size, NSWindow *window) {
  if (!pixels || pixels->getLx() < 1 || pixels->getLy() < 1) return nil;
  static_assert(sizeof(TPixel32) == 4, "one byte a channel");
  const int lx = pixels->getLx(), ly = pixels->getLy();
  NSMutableData *data = [NSMutableData dataWithLength:4 * size_t(lx) * ly];
  uint8_t *to         = (uint8_t *)data.mutableBytes;
  for (int y = ly - 1; y >= 0; --y)  // the core's rows go up
    for (const TPixel32 *p = pixels->pixels(y), *end = p + lx; p < end; ++p, to += 4)
      to[0] = p->r, to[1] = p->g, to[2] = p->b, to[3] = p->m;
  CGDataProviderRef source = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  CGImageRef image         = CGImageCreate(
      lx, ly, 8, 32, 4 * size_t(lx), spaceOf(window).CGColorSpace,
      (CGBitmapInfo)kCGImageAlphaPremultipliedLast | (CGBitmapInfo)kCGBitmapByteOrder32Big, source,
      nullptr, false, kCGRenderingIntentDefault);
  CGDataProviderRelease(source);
  if (!image) return nil;
  NSImage *picture = [[NSImage alloc] initWithCGImage:image size:size];
  CGImageRelease(image);
  return picture;
}

NSColor *ntColor(const TPixel32 &color, NSWindow *window) {
  const CGFloat parts[] = {color.r / 255., color.g / 255., color.b / 255., color.m / 255.};
  return [NSColor colorWithColorSpace:spaceOf(window) components:parts count:4];
}
