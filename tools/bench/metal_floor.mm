// The least time there can be from an event to the screen: a window that
// shows 84 textures of 512 x 512 and does nothing else, sent an event every
// 4 ms. Section 8.1 of doc/nexttoonz_native_shell_tools.md goes by it.
//
//   clang++ -std=c++17 -fobjc-arc -O2 tools/bench/metal_floor.mm -o <program>
//     -framework Cocoa -framework Metal -framework QuartzCore -framework CoreVideo
//   <program> [<ms>]          as the native shell shows its pictures
//   <program> [<ms>] paced    once each time the screen refreshes, one on its way
//
// <ms>: how long each picture keeps the main thread busy before it is shown.
// It opens a window over the whole screen for five seconds.
#import <Cocoa/Cocoa.h>
#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

static double now() { return NSProcessInfo.processInfo.systemUptime; }

struct Frame {
  double event, busy, shown = 0;
};
static std::vector<Frame> frames;
static double busyMs;
static bool isPaced, isTiming;

static NSString *const kShaders = @R"(
#include <metal_stdlib>
using namespace metal;
struct Corner { float4 at [[position]]; float2 on; };
vertex Corner corner(uint i [[vertex_id]], constant float4 &rect [[buffer(0)]],
                     constant float2 &size [[buffer(1)]]) {
  Corner c;
  c.on = float2(i & 1, i >> 1);
  float2 p = (rect.xy + c.on * rect.zw) / size * 2 - 1;
  c.at = float4(p.x, -p.y, 0, 1);
  return c;
}
fragment float4 pixel(Corner c [[stage_in]], texture2d<float> t [[texture(0)]]) {
  return t.sample(sampler(filter::nearest), c.on);
})";

@interface View : NSView
@property double event, drawn;
@end

@implementation View {
  id<MTLDevice> _device;
  id<MTLCommandQueue> _queue;
  id<MTLRenderPipelineState> _pipeline;
  NSMutableArray<id<MTLTexture>> *_tiles;
  int _waiting;
  bool _isLate;
}

- (instancetype)initWithFrame:(NSRect)frame {
  self      = [super initWithFrame:frame];
  _device   = MTLCreateSystemDefaultDevice();
  _queue    = [_device newCommandQueue];
  auto *how = [MTLRenderPipelineDescriptor new];
  id<MTLLibrary> shaders = [_device newLibraryWithSource:kShaders options:nil error:nil];
  how.vertexFunction     = [shaders newFunctionWithName:@"corner"];
  how.fragmentFunction   = [shaders newFunctionWithName:@"pixel"];
  how.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
  _pipeline = [_device newRenderPipelineStateWithDescriptor:how error:nil];
  _tiles    = [NSMutableArray array];
  for (uint32_t i = 0; i < 84; ++i) {
    auto *what = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                    width:512
                                                                   height:512
                                                                mipmapped:NO];
    id<MTLTexture> tile = [_device newTextureWithDescriptor:what];
    std::vector<uint32_t> pixels(512 * 512, 0xff203040u + i * 0x010203u);
    [tile replaceRegion:MTLRegionMake2D(0, 0, 512, 512)
            mipmapLevel:0
              withBytes:pixels.data()
            bytesPerRow:2048];
    [_tiles addObject:tile];
  }
  self.wantsLayer                = YES;
  self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
  return self;
}

- (CALayer *)makeBackingLayer {
  CAMetalLayer *layer = [CAMetalLayer layer];
  layer.device        = _device;
  layer.pixelFormat   = MTLPixelFormatBGRA8Unorm;
  layer.opaque        = YES;
  layer.colorspace    = nil;
  return layer;
}
- (BOOL)wantsUpdateLayer {
  return YES;
}
- (void)displayLayer:(CALayer *)of {
  if (!isPaced) [self show];
}
- (void)tick {
  if (self.event != self.drawn) [self show];
}

- (void)show {
  if (_waiting >= (isPaced ? 1 : 2)) {
    _isLate = true;
    return;
  }
  self.drawn         = self.event;
  const double start = now();
  while (now() < start + busyMs / 1000) {
  }
  id<CAMetalDrawable> screen = [(CAMetalLayer *)self.layer nextDrawable];
  if (!screen) return;
  id<MTLCommandBuffer> commands  = [_queue commandBuffer];
  MTLRenderPassDescriptor *pass  = [MTLRenderPassDescriptor renderPassDescriptor];
  pass.colorAttachments[0].texture     = screen.texture;
  pass.colorAttachments[0].loadAction  = MTLLoadActionClear;
  pass.colorAttachments[0].storeAction = MTLStoreActionStore;
  id<MTLRenderCommandEncoder> draw     = [commands renderCommandEncoderWithDescriptor:pass];
  [draw setRenderPipelineState:_pipeline];
  const float size[] = {(float)screen.texture.width, (float)screen.texture.height};
  [draw setVertexBytes:size length:sizeof size atIndex:1];
  for (int i = 0; i < 84; ++i) {
    // another picture each time
    const float rect[] = {i % 12 * 512 - float(frames.size() * 8 % 512), i / 12 * 512 - 100.f, 512, 512};
    [draw setVertexBytes:rect length:sizeof rect atIndex:0];
    [draw setFragmentTexture:_tiles[i] atIndex:0];
    [draw drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
  }
  [draw endEncoding];
  ++_waiting;
  const size_t n = isTiming ? frames.size() : size_t(-1);
  [screen addPresentedHandler:^(id<MTLDrawable> shown) {
    const double at = shown.presentedTime;
    dispatch_async(dispatch_get_main_queue(), ^{
      if (n < frames.size()) frames[n].shown = at;
      --self->_waiting;
      if (self->_isLate) {
        self->_isLate = false;
        [self show];
      }
    });
  }];
  [commands presentDrawable:screen];
  [commands commit];
  if (isTiming) frames.push_back({self.event, 1000 * (now() - start)});
}
@end

static View *view;
static CVReturn refreshed(CVDisplayLinkRef, const CVTimeStamp *, const CVTimeStamp *, CVOptionFlags,
                          CVOptionFlags *, void *) {
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 4 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
    [view tick];
  });
  return kCVReturnSuccess;
}

static void report() {
  std::vector<double> wait, busy;
  double first = 0, last = 0;
  for (const Frame &f : frames) {
    busy.push_back(f.busy);
    if (f.shown <= 0) continue;
    wait.push_back(1000 * (f.shown - f.event));
    if (!first) first = f.shown;
    last = f.shown;
  }
  if (wait.size() < 2) exit((printf("nothing was shown\n"), 1));
  std::sort(wait.begin(), wait.end());
  std::sort(busy.begin(), busy.end());
  const CGSize size = ((CAMetalLayer *)view.layer).drawableSize;
  printf("%.0f x %.0f, %s, busy %g ms: event to screen %.1f ms (9 of 10 below %.1f), %.0f pictures a "
         "second, main thread %.1f ms\n",
         size.width, size.height, isPaced ? "paced" : "as the shell", busyMs, wait[wait.size() / 2],
         wait[wait.size() * 9 / 10], (wait.size() - 1) / (last - first), busy[busy.size() / 2]);
  exit(0);
}

int main(int argc, char **argv) {
  @autoreleasepool {
    for (int i = 1; i < argc; ++i)
      if (!strcmp(argv[i], "paced"))
        isPaced = true;
      else
        busyMs = atof(argv[i]);
    [NSApplication sharedApplication];
    NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
    NSScreen *screen       = NSScreen.screens[0];
    for (NSScreen *s in NSScreen.screens)
      if (s.backingScaleFactor > screen.backingScaleFactor) screen = s;
    static NSWindow *window;
    window = [[NSWindow alloc] initWithContentRect:screen.visibleFrame
                                                   styleMask:NSWindowStyleMaskTitled
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    view               = [[View alloc] initWithFrame:screen.visibleFrame];
    window.contentView = view;
    CAMetalLayer *layer = (CAMetalLayer *)view.layer;
    const CGFloat ratio = screen.backingScaleFactor;
    layer.contentsScale = ratio;
    layer.drawableSize  = CGSizeMake(view.bounds.size.width * ratio, view.bounds.size.height * ratio);
    window.level              = NSFloatingWindowLevel;  // what is behind others is not shown
    window.ignoresMouseEvents = YES;
    // First on the main screen and then moved: made on another one, it would
    // not be on the space that one shows
    [window setFrameOrigin:NSScreen.mainScreen.visibleFrame.origin];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 4), dispatch_get_main_queue(), ^{
      [NSApp activateIgnoringOtherApps:YES];
      [window orderFrontRegardless];
      [window setFrameOrigin:screen.visibleFrame.origin];
    });
    if (isPaced) {
      CVDisplayLinkRef link;
      CVDisplayLinkCreateWithCGDisplay([screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue], &link);
      CVDisplayLinkSetOutputCallback(link, refreshed, nullptr);
      CVDisplayLinkStart(link);
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC / 2), dispatch_get_main_queue(), ^{
      isTiming         = true;
      __block int left = 720;
      [NSTimer scheduledTimerWithTimeInterval:1 / 240.
                                      repeats:YES
                                        block:^(NSTimer *timer) {
                                          if (left-- <= 0) {
                                            [timer invalidate];
                                            dispatch_after(
                                                dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2),
                                                dispatch_get_main_queue(), ^{
                                                  report();
                                                });
                                            return;
                                          }
                                          view.event = now();
                                          if (!isPaced) view.needsDisplay = YES;
                                        }];
    });
    [NSApp run];
  }
}
