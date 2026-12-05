// The iPad demo shell (step 14.1 of doc/nexttoonz_core_noqt.md): three
// levels of the reference project, read and drawn by the core without Qt,
// and since step 18f three of its scenes, loaded by toonzlib and drawn on
// the camera stand. Nothing more: no editing. Made to be thrown away; the
// core is reached only through demo_core.h.
//
// A tap on the segments switches the level, the slider picks the frame, the
// button plays the level. A vector level zooms with two fingers and is drawn
// again at the new size when the fingers lift (the core's canvas IR and
// Skia); a raster level is enlarged as a picture. The corner shows the
// level, its format, the frame and how long reading and drawing it took;
// for a scene, its name, the frame, the size and how long drawing it took.
//
// Started with --dump-camstand <folder> it draws frames of the scenes into
// that folder (raw B G R A, the top row first) and quits: the comparison
// with the desktop's camera stand (step 18f).

#import <UIKit/UIKit.h>

#include "demo_core.h"

#include <algorithm>
#include <cmath>

namespace {
struct DemoLevelInfo {
  NSString *title;
  NSString *file;    // in the bundle's levels/ folder
  NSString *format;
};
const DemoLevelInfo kLevels[] = {
    {@"Toonz raster", @"tz_rect.tlv", @"tlv"},
    {@"Vector", @"vec_circle.pli", @"pli"},
    {@"Full colour", @"bg_gradient..png", @"png"},
};
const int kLevelCount = sizeof kLevels / sizeof kLevels[0];
// the scenes, in the bundle's project/reference_project/scenes
NSString *const kScenes[] = {@"vector_basic", @"raster_png_basic",
                             @"toonz_raster_basic"};
const int kSceneCount = sizeof kScenes / sizeof kScenes[0];
}  // namespace

@interface DemoViewController : UIViewController <UIScrollViewDelegate>
@end

@implementation DemoViewController {
  NtDemoLevel *_levels[kLevelCount];
  NtDemoScene *_scenes[kSceneCount];
  int _current;  // a level, or kLevelCount: the scenes
  int _scene;
  UISegmentedControl *_scenePicker;
  int _frame;
  UISegmentedControl *_picker;
  UIScrollView *_scroll;
  UIImageView *_imageView;
  UISlider *_slider;
  UIButton *_play;
  UILabel *_info;
  NSTimer *_timer;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.view.backgroundColor = UIColor.systemGray5Color;

  nt_demo_init();
  [self setUpPlaces];
  NSString *folder =
      [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"levels"];
  NSMutableArray *titles = [NSMutableArray array];
  for (int i = 0; i < kLevelCount; ++i) {
    NSString *path = [folder stringByAppendingPathComponent:kLevels[i].file];
    _levels[i] = nt_demo_level_open(path.fileSystemRepresentation);
    [titles addObject:kLevels[i].title];
  }
  [titles addObject:@"Scene"];
  NSString *project = [NSBundle.mainBundle.resourcePath
      stringByAppendingPathComponent:@"project/reference_project"];
  NSMutableArray *sceneTitles = [NSMutableArray array];
  for (int i = 0; i < kSceneCount; ++i) {
    NSString *path = [[project stringByAppendingPathComponent:@"scenes"]
        stringByAppendingPathComponent:[kScenes[i]
                                           stringByAppendingString:@".tnz"]];
    _scenes[i] = nt_demo_scene_open(path.fileSystemRepresentation,
                                    project.fileSystemRepresentation);
    [sceneTitles addObject:kScenes[i]];
  }
  _scenePicker = [[UISegmentedControl alloc] initWithItems:sceneTitles];
  _scenePicker.selectedSegmentIndex = 0;
  _scenePicker.hidden = YES;
  [_scenePicker addTarget:self action:@selector(pickScene)
         forControlEvents:UIControlEventValueChanged];

  _picker = [[UISegmentedControl alloc] initWithItems:titles];
  _picker.selectedSegmentIndex = 0;
  [_picker addTarget:self action:@selector(pickLevel)
      forControlEvents:UIControlEventValueChanged];

  _scroll = [[UIScrollView alloc] init];
  _scroll.delegate = self;
  _scroll.minimumZoomScale = 1;
  _scroll.maximumZoomScale = 8;
  _scroll.backgroundColor = UIColor.whiteColor;
  _imageView = [[UIImageView alloc] init];
  _imageView.contentMode = UIViewContentModeScaleAspectFit;
  [_scroll addSubview:_imageView];

  _slider = [[UISlider alloc] init];
  [_slider addTarget:self action:@selector(pickFrame)
      forControlEvents:UIControlEventValueChanged];
  _play = [UIButton buttonWithType:UIButtonTypeSystem];
  [_play setTitle:@"Play" forState:UIControlStateNormal];
  [_play addTarget:self action:@selector(togglePlay)
      forControlEvents:UIControlEventTouchUpInside];

  _info = [[UILabel alloc] init];
  _info.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
  _info.textColor = UIColor.secondaryLabelColor;

  for (UIView *v in @[ _picker, _scenePicker, _scroll, _slider, _play, _info ]) {
    v.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:v];
  }
  UILayoutGuide *g = self.view.safeAreaLayoutGuide;
  [NSLayoutConstraint activateConstraints:@[
    [_picker.topAnchor constraintEqualToAnchor:g.topAnchor constant:12],
    [_picker.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_scenePicker.topAnchor constraintEqualToAnchor:_picker.bottomAnchor constant:8],
    [_scenePicker.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_scroll.topAnchor constraintEqualToAnchor:_scenePicker.bottomAnchor constant:12],
    [_scroll.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:12],
    [_scroll.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-12],
    [_scroll.bottomAnchor constraintEqualToAnchor:_slider.topAnchor constant:-12],
    [_play.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:16],
    [_play.centerYAnchor constraintEqualToAnchor:_slider.centerYAnchor],
    [_play.widthAnchor constraintEqualToConstant:60],
    [_slider.leadingAnchor constraintEqualToAnchor:_play.trailingAnchor constant:12],
    [_slider.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-16],
    [_slider.bottomAnchor constraintEqualToAnchor:_info.topAnchor constant:-8],
    [_info.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:16],
    [_info.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-16],
    [_info.bottomAnchor constraintEqualToAnchor:g.bottomAnchor constant:-8],
  ]];
  [self pickLevel];
}

// The stuff folder and the standard places (step 18e, decision Q18-H: the
// shell's arrangement, not the iPad product's): the bundle's minimal stuff
// copied once to Library/Application Support, where the core may write.
- (void)setUpPlaces {
  NSFileManager *fm = NSFileManager.defaultManager;
  NSString *documents = NSSearchPathForDirectoriesInDomains(
      NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
  NSString *caches = NSSearchPathForDirectoriesInDomains(
      NSCachesDirectory, NSUserDomainMask, YES).firstObject;
  NSString *support = NSSearchPathForDirectoriesInDomains(
      NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
  [fm createDirectoryAtPath:support withIntermediateDirectories:YES
                 attributes:nil error:nil];
  NSString *stuff = [support stringByAppendingPathComponent:@"stuff"];
  if (![fm fileExistsAtPath:stuff])
    [fm copyItemAtPath:[NSBundle.mainBundle.resourcePath
                           stringByAppendingPathComponent:@"stuff"]
                toPath:stuff error:nil];
  nt_demo_set_places(stuff.fileSystemRepresentation,
                     documents.fileSystemRepresentation,
                     caches.fileSystemRepresentation,
                     support.fileSystemRepresentation,
                     NSBundle.mainBundle.executablePath.fileSystemRepresentation);
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  if (_scroll.zoomScale == 1) {
    _imageView.frame = _scroll.bounds;
    _scroll.contentSize = _scroll.bounds.size;
    [self drawFrame];
  }
}

- (BOOL)sceneMode {
  return _current == kLevelCount;
}

- (int)frameCount {
  return [self sceneMode] ? nt_demo_scene_frame_count(_scenes[_scene])
                          : nt_demo_level_frame_count(_levels[_current]);
}

- (void)pickScene {
  _scene = (int)_scenePicker.selectedSegmentIndex;
  [self pickLevel];
}

- (void)pickLevel {
  _current = (int)_picker.selectedSegmentIndex;
  _scenePicker.hidden = ![self sceneMode];
  _frame = 0;
  int count = [self frameCount];
  _slider.minimumValue = 0;
  _slider.maximumValue = std::max(0, count - 1);
  _slider.value = 0;
  [_scroll setZoomScale:1 animated:NO];
  [self drawFrame];
}

- (void)pickFrame {
  int frame = (int)std::lround(_slider.value);
  if (frame == _frame) return;
  _frame = frame;
  [self drawFrame];
}

- (void)togglePlay {
  if (_timer) {
    [_timer invalidate];
    _timer = nil;
    [_play setTitle:@"Play" forState:UIControlStateNormal];
    return;
  }
  [_play setTitle:@"Stop" forState:UIControlStateNormal];
  _timer = [NSTimer scheduledTimerWithTimeInterval:1.0 / 12
                                           repeats:YES
                                             block:^(NSTimer *t) {
    int count = [self frameCount];
    if (count == 0) return;
    self->_frame = (self->_frame + 1) % count;
    self->_slider.value = self->_frame;
    [self drawFrame];
  }];
}

// The frame, drawn by the core: a vector level at the size the picture has
// on the screen now (zoom included), a raster level at its own.
- (void)drawFrame {
  if ([self sceneMode]) {
    [self drawSceneFrame];
    return;
  }
  NtDemoLevel *level = _levels[_current];
  if (!level) {
    _imageView.image = nil;
    _info.text = [NSString stringWithFormat:@"%@: could not be read",
                                            kLevels[_current].file];
    return;
  }
  double scale = 1;
  CGFloat zoom = _scroll.zoomScale * self.view.window.screen.scale;
  if (zoom <= 0) zoom = UIScreen.mainScreen.scale;
  if (nt_demo_level_is_vector(level)) {
    double w, h;
    nt_demo_level_size(level, &w, &h);
    CGSize box = _scroll.bounds.size;
    if (box.width <= 0 || w <= 0) return;
    double fit = std::min(box.width / w, box.height / h);
    scale = fit * zoom;
    // no larger than 4096 pixels across
    scale = std::min(scale, 4096 / std::max(w, h));
  }
  NtDemoImage image;
  if (!nt_demo_level_render(level, _frame, scale, &image)) {
    _info.text = [NSString stringWithFormat:@"%@: frame %d could not be drawn",
                                            kLevels[_current].file, _frame + 1];
    return;
  }
  [self show:image];
  _info.text = [NSString
      stringWithFormat:@"%@  ·  %@  ·  frame %d/%d  ·  %dx%d px  ·  %.1f ms",
                       kLevels[_current].file, kLevels[_current].format,
                       _frame + 1, nt_demo_level_frame_count(level), image.width,
                       image.height, image.milliseconds];
  nt_demo_image_free(&image);
}

- (void)show:(const NtDemoImage &)image {
  CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
  CGContextRef bitmap = CGBitmapContextCreate(
      image.pixels, image.width, image.height, 8, image.bytes_per_row, rgb,
      kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
  CGImageRef cg = CGBitmapContextCreateImage(bitmap);
  _imageView.image = [UIImage imageWithCGImage:cg];
  CGImageRelease(cg);
  CGContextRelease(bitmap);
  CGColorSpaceRelease(rgb);
}

// A scene's frame on the camera stand, at the size the picture has on the
// screen now (zoom included)
- (void)drawSceneFrame {
  NtDemoScene *scene = _scenes[_scene];
  if (!scene) {
    _imageView.image = nil;
    _info.text = [NSString stringWithFormat:@"%@: could not be loaded",
                                            kScenes[_scene]];
    return;
  }
  int cw, ch;
  nt_demo_scene_camera_size(scene, &cw, &ch);
  CGSize box = _scroll.bounds.size;
  if (box.width <= 0 || cw <= 0 || ch <= 0) return;
  CGFloat zoom = _scroll.zoomScale * self.view.window.screen.scale;
  if (zoom <= 0) zoom = UIScreen.mainScreen.scale;
  double fit = std::min(box.width / cw, box.height / ch) * zoom;
  fit = std::min(fit, 4096.0 / std::max(cw, ch));
  const int w = std::max(1, (int)std::lround(cw * fit));
  const int h = std::max(1, (int)std::lround(ch * fit));
  NtDemoImage image;
  if (!nt_demo_scene_render(scene, _frame, w, h, &image)) {
    _info.text = [NSString stringWithFormat:@"%@: frame %d could not be drawn",
                                            kScenes[_scene], _frame + 1];
    return;
  }
  [self show:image];
  _info.text = [NSString
      stringWithFormat:@"%@  ·  camera stand  ·  frame %d/%d  ·  %dx%d px  ·  %.1f ms",
                       kScenes[_scene], _frame + 1,
                       nt_demo_scene_frame_count(scene), image.width,
                       image.height, image.milliseconds];
  nt_demo_image_free(&image);
}

// --dump-camstand <folder>: frames of the scenes, for the comparison with
// the desktop (<scene>_<frame>_<width>x<height>.bgra)
- (void)dumpCamstandTo:(NSString *)folder {
  [NSFileManager.defaultManager createDirectoryAtPath:folder
                          withIntermediateDirectories:YES
                                           attributes:nil
                                                error:nil];
  for (int i = 0; i < kSceneCount; ++i) {
    NtDemoScene *scene = _scenes[i];
    const int count = nt_demo_scene_frame_count(scene);
    for (int frame : {0, count / 2, count - 1}) {
      NtDemoImage image;
      if (!nt_demo_scene_render(scene, frame, 640, 360, &image)) {
        NSLog(@"dump: %@ frame %d could not be drawn", kScenes[i], frame);
        continue;
      }
      NSString *name = [NSString stringWithFormat:@"%@_%d_%dx%d.bgra",
                                                  kScenes[i], frame,
                                                  image.width, image.height];
      [[NSData dataWithBytes:image.pixels
                      length:(NSUInteger)image.bytes_per_row * image.height]
          writeToFile:[folder stringByAppendingPathComponent:name]
           atomically:YES];
      nt_demo_image_free(&image);
    }
  }
}

- (UIView *)viewForZoomingInScrollView:(UIScrollView *)scrollView {
  return _imageView;
}

// a vector frame is drawn again for its new size on the screen
- (void)scrollViewDidEndZooming:(UIScrollView *)scrollView
                       withView:(UIView *)view
                        atScale:(CGFloat)scale {
  if ([self sceneMode] || nt_demo_level_is_vector(_levels[_current]))
    [self drawFrame];
}

@end

@interface DemoAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow *window;
@end

@implementation DemoAppDelegate
- (BOOL)application:(UIApplication *)application
    didFinishLaunchingWithOptions:(NSDictionary *)options {
  self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
  DemoViewController *controller = [[DemoViewController alloc] init];
  self.window.rootViewController = controller;
  [self.window makeKeyAndVisible];
  NSArray<NSString *> *args = NSProcessInfo.processInfo.arguments;
  NSUInteger at = [args indexOfObject:@"--dump-camstand"];
  if (at != NSNotFound && at + 1 < args.count) {
    [controller loadViewIfNeeded];
    [controller dumpCamstandTo:args[at + 1]];
    exit(0);
  }
  return YES;
}
@end

int main(int argc, char *argv[]) {
  @autoreleasepool {
    return UIApplicationMain(argc, argv, nil,
                             NSStringFromClass([DemoAppDelegate class]));
  }
}
