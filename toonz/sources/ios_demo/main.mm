// The iPad demo shell (step 14.1 of doc/nexttoonz_core_noqt.md): three
// levels of the reference project, read and drawn by the core without Qt,
// since step 18f three of its scenes, loaded by toonzlib and drawn on the
// camera stand, and since step 19h four scenes with effects, rendered by
// stdfx through the engine API. Since step 21g the scenes on the camera stand
// have a few buttons that edit their xsheet. Made to be thrown away; the core
// is reached only through demo_core.h.
//
// A tap on the segments switches the level, the slider picks the frame, the
// button plays the level. A vector level zooms with two fingers and is drawn
// again at the new size when the fingers lift (the core's canvas IR and
// Skia); a raster level is enlarged as a picture. The corner shows the
// level, its format, the frame and how long reading and drawing it took;
// for a scene, its name, the frame, the size and how long drawing it took;
// for a render, also what it had to leave out (an effect the iPad does not
// have).
//
// The last segment is a viewer of the same scenes (step 3 of
// doc/nexttoonz_phase3_canvas.md): the table, the camera's box, the safe
// areas and the field guide around the scene, moved and zoomed with the
// fingers, two taps to go back.
//
// Started with --dump-camstand <folder> it draws frames of the scenes into
// that folder (raw B G R A, the top row first) and quits: the comparison
// with the desktop's camera stand (step 18f). With --dump-fx <folder>, every
// frame of the scenes with effects (step 19h).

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
                             @"toonz_raster_basic", @"stage_showcase",
                             @"plastic_basic"};
const int kSceneCount = sizeof kScenes / sizeof kScenes[0];
const int kDumpedSceneCount = 3;  // the ones the --dump- options draw
// the commands on their xsheet
const struct {
  NSString *title;
  NtDemoEdit edit;
} kEdits[]           = {{@"Hold longer", NT_DEMO_HOLD_LONGER},
                        {@"Duplicate column", NT_DEMO_DUPLICATE_COLUMN},
                        {@"Delete cells", NT_DEMO_DELETE_CELLS},
                        {@"Undo", NT_DEMO_UNDO},
                        {@"Redo", NT_DEMO_REDO}};
const int kEditCount = sizeof kEdits / sizeof kEdits[0];
// the scenes with effects, in the same folder (tests/unit/engine/
// test_fx_frames.cpp renders the same on the desktop)
struct DemoFxInfo {
  NSString *title;
  NSString *scene;
};
const DemoFxInfo kFx[] = {
    {@"Blur", @"fx_blur_over_colorcard"},
    {@"Particles", @"particles_basic"},
    {@"One fx a frame", @"fx_sweep_iwa_a"},
    {@"Shader fx", @"shader_fx"},
};
const int kFxCount = sizeof kFx / sizeof kFx[0];
// fx_sweep_iwa_a shows one effect a frame
NSString *const kSweep[] = {@"Adjust Exposure",
                            @"Barrel Distort",
                            @"Bloom",
                            @"Bokeh Advanced",
                            @"Bokeh",
                            @"Bokeh Ref",
                            @"Corridor Gradient",
                            @"Directional Blur",
                            @"Floor Bump",
                            @"Flow Blur",
                            @"Flow Paint Brush",
                            @"Fractal Noise",
                            @"Glare",
                            @"Gradient Warp",
                            @"Linear Gradient",
                            @"Motion Blur"};
const int kSweepCount    = sizeof kSweep / sizeof kSweep[0];
}  // namespace

@interface DemoViewController
    : UIViewController <UIScrollViewDelegate, UIGestureRecognizerDelegate>
@end

@implementation DemoViewController {
  NtDemoLevel *_levels[kLevelCount];
  NtDemoScene *_scenes[kSceneCount];
  // a level, or kLevelCount: the scenes; kLevelCount + 1: the effects
  int _current;
  int _scene;
  UISegmentedControl *_scenePicker;
  UIStackView *_edits;  // the commands on the scene's xsheet
  NSString *_editNote;  // why the last one did nothing
  NtDemoFxScene *_fxs[kFxCount];
  int _fx;
  UISegmentedControl *_fxPicker;
  // the viewer (step 3 of doc/nexttoonz_phase3_canvas.md): its own view on
  // top of the scroll view, panned with one finger or two, zoomed with two
  UIImageView *_viewer;
  UIStackView *_overlays;  // what it shows around the scene
  NtDemoView _view;        // the pan in pixels of the screen
  int _frame;
  UISegmentedControl *_picker;
  UIScrollView *_scroll;
  UIImageView *_imageView;
  UISlider *_slider;
  UIButton *_play;
  UIButton *_licences;
  UILabel *_info;
  NSTimer *_timer;
  BOOL _rendering;    // inside a render, which handles events
  BOOL _renderAgain;  // another frame was asked for meanwhile
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.view.backgroundColor = UIColor.systemGray5Color;

  [self setUpCore];
  NSString *folder =
      [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"levels"];
  NSMutableArray *titles = [NSMutableArray array];
  for (int i = 0; i < kLevelCount; ++i) {
    NSString *path = [folder stringByAppendingPathComponent:kLevels[i].file];
    _levels[i] = nt_demo_level_open(path.fileSystemRepresentation);
    [titles addObject:kLevels[i].title];
  }
  [titles addObject:@"Scene"];
  [titles addObject:@"Fx"];
  [titles addObject:@"Viewer"];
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

  _edits         = [[UIStackView alloc] init];
  _edits.spacing = 20;
  _edits.hidden  = YES;
  for (int i = 0; i < kEditCount; ++i) {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    [button setTitle:kEdits[i].title forState:UIControlStateNormal];
    button.tag = kEdits[i].edit;
    [button addTarget:self action:@selector(edit:) forControlEvents:UIControlEventTouchUpInside];
    [_edits addArrangedSubview:button];
  }

  NSMutableArray *fxTitles = [NSMutableArray array];
  for (int i = 0; i < kFxCount; ++i) {
    NSString *path = [[project stringByAppendingPathComponent:@"scenes"]
        stringByAppendingPathComponent:[kFx[i].scene stringByAppendingString:@".tnz"]];
    _fxs[i]        = nt_demo_fx_open(path.fileSystemRepresentation);
    [fxTitles addObject:kFx[i].title];
  }
  _fxPicker                      = [[UISegmentedControl alloc] initWithItems:fxTitles];
  _fxPicker.selectedSegmentIndex = 0;
  _fxPicker.hidden               = YES;
  [_fxPicker addTarget:self action:@selector(pickFx) forControlEvents:UIControlEventValueChanged];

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

  _view = {1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 30, 20};  // the desktop's angles
  _viewer                        = [[UIImageView alloc] init];
  _viewer.hidden                 = YES;
  _viewer.userInteractionEnabled = YES;
  [_viewer addGestureRecognizer:[[UIPanGestureRecognizer alloc]
                                    initWithTarget:self
                                            action:@selector(panViewer:)]];
  [_viewer addGestureRecognizer:[[UIPinchGestureRecognizer alloc]
                                    initWithTarget:self
                                            action:@selector(pinchViewer:)]];
  UITapGestureRecognizer *twice =
      [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(resetViewer)];
  twice.numberOfTapsRequired = 2;
  [_viewer addGestureRecognizer:twice];
  for (UIGestureRecognizer *g in _viewer.gestureRecognizers) g.delegate = self;
  _overlays         = [[UIStackView alloc] init];
  _overlays.spacing = 20;
  _overlays.hidden  = YES;
  for (NSString *title in @[ @"Table", @"Camera BG", @"Camera box", @"Safe area", @"Field guide",
                              @"3D" ]) {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    [button setTitle:title forState:UIControlStateNormal];
    button.tag = (NSInteger)_overlays.arrangedSubviews.count;
    [button addTarget:self
                  action:@selector(toggleOverlay:)
        forControlEvents:UIControlEventTouchUpInside];
    [_overlays addArrangedSubview:button];
  }
  [self markOverlays];

  _slider = [[UISlider alloc] init];
  [_slider addTarget:self action:@selector(pickFrame)
      forControlEvents:UIControlEventValueChanged];
  _play = [UIButton buttonWithType:UIButtonTypeSystem];
  [_play setTitle:@"Play" forState:UIControlStateNormal];
  [_play addTarget:self action:@selector(togglePlay)
      forControlEvents:UIControlEventTouchUpInside];

  _licences = [UIButton buttonWithType:UIButtonTypeSystem];
  [_licences setTitle:@"Licences" forState:UIControlStateNormal];
  [_licences addTarget:self action:@selector(showLicences)
      forControlEvents:UIControlEventTouchUpInside];

  _info = [[UILabel alloc] init];
  _info.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
  _info.textColor = UIColor.secondaryLabelColor;
  _info.numberOfLines = 0;  // the warnings go on lines of their own

  for (UIView *v in @[ _picker, _scenePicker, _edits, _overlays, _fxPicker, _scroll, _viewer, _slider, _play, _licences, _info ]) {
    v.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:v];
  }
  UILayoutGuide *g = self.view.safeAreaLayoutGuide;
  [NSLayoutConstraint activateConstraints:@[
    [_picker.topAnchor constraintEqualToAnchor:g.topAnchor constant:12],
    [_picker.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_scenePicker.topAnchor constraintEqualToAnchor:_picker.bottomAnchor constant:8],
    [_scenePicker.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_fxPicker.topAnchor constraintEqualToAnchor:_scenePicker.topAnchor],
    [_fxPicker.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_edits.topAnchor constraintEqualToAnchor:_scenePicker.bottomAnchor constant:8],
    [_edits.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_overlays.topAnchor constraintEqualToAnchor:_edits.topAnchor],
    [_overlays.centerXAnchor constraintEqualToAnchor:g.centerXAnchor],
    [_viewer.topAnchor constraintEqualToAnchor:_scroll.topAnchor],
    [_viewer.bottomAnchor constraintEqualToAnchor:_scroll.bottomAnchor],
    [_viewer.leadingAnchor constraintEqualToAnchor:_scroll.leadingAnchor],
    [_viewer.trailingAnchor constraintEqualToAnchor:_scroll.trailingAnchor],
    [_scroll.topAnchor constraintEqualToAnchor:_edits.bottomAnchor constant:8],
    [_scroll.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:12],
    [_scroll.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-12],
    [_scroll.bottomAnchor constraintEqualToAnchor:_slider.topAnchor constant:-12],
    [_play.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:16],
    [_play.centerYAnchor constraintEqualToAnchor:_slider.centerYAnchor],
    [_play.widthAnchor constraintEqualToConstant:60],
    [_slider.leadingAnchor constraintEqualToAnchor:_play.trailingAnchor constant:12],
    [_slider.trailingAnchor constraintEqualToAnchor:_licences.leadingAnchor constant:-12],
    [_licences.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-16],
    [_licences.centerYAnchor constraintEqualToAnchor:_slider.centerYAnchor],
    [_licences.widthAnchor constraintEqualToConstant:80],
    [_slider.bottomAnchor constraintEqualToAnchor:_info.topAnchor constant:-8],
    [_info.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:16],
    [_info.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-16],
    [_info.bottomAnchor constraintEqualToAnchor:g.bottomAnchor constant:-8],
  ]];
  [self pickLevel];
}

// The licences of what is in this program: the texts run_demo.sh put into the
// bundle's licences folder, one after the other.
- (void)showLicences {
  NSString *folder =
      [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"licences"];
  NSMutableString *all = [NSMutableString string];
  NSArray<NSString *> *files =
      [NSFileManager.defaultManager contentsOfDirectoryAtPath:folder error:nil];
  for (NSString *file in
       [files sortedArrayUsingSelector:@selector(localizedStandardCompare:)]) {
    NSString *path = [folder stringByAppendingPathComponent:file];
    // some are older than UTF-8
    NSString *text = [NSString stringWithContentsOfFile:path
                                               encoding:NSUTF8StringEncoding
                                                  error:nil]
                         ?: [NSString stringWithContentsOfFile:path
                                                      encoding:NSISOLatin1StringEncoding
                                                         error:nil];
    NSString *name = [file.stringByDeletingPathExtension
        stringByReplacingOccurrencesOfString:@"LICENSE_"
                                  withString:@""];
    if ([name isEqualToString:@"LICENSE"]) name = @"OpenToonz";
    [all appendFormat:@"■ %@\n\n%@\n\n\n", name, text];
  }
  UITextView *view = [[UITextView alloc] init];
  view.editable    = NO;
  view.font = [UIFont monospacedSystemFontOfSize:11 weight:UIFontWeightRegular];
  view.text = all;
  UIViewController *page = [[UIViewController alloc] init];
  page.title             = @"Licences";
  page.view              = view;
  page.navigationItem.rightBarButtonItem =
      [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone
                                                    target:self
                                                    action:@selector(hideLicences)];
  [self presentViewController:[[UINavigationController alloc]
                                  initWithRootViewController:page]
                     animated:YES
                   completion:nil];
}

- (void)hideLicences {
  [self dismissViewControllerAnimated:YES completion:nil];
}

// The stuff folder and the standard places (step 18e, decision Q18-H: the
// shell's arrangement, not the iPad product's): the bundle's minimal stuff
// copied once to Library/Application Support, where the core may write; and
// the engine.
- (void)setUpCore {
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
  // the library, for one copied before the bundle had it (step 9 of
  // doc/nexttoonz_phase3_canvas.md: the shader effects' interfaces)
  NSString *library = [stuff stringByAppendingPathComponent:@"library"];
  if (![fm fileExistsAtPath:library])
    [fm copyItemAtPath:[NSBundle.mainBundle.resourcePath
                           stringByAppendingPathComponent:@"stuff/library"]
                toPath:library error:nil];
  nt_demo_start(stuff.fileSystemRepresentation, documents.fileSystemRepresentation,
                caches.fileSystemRepresentation, support.fileSystemRepresentation,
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

- (BOOL)fxMode {
  return _current == kLevelCount + 1;
}

- (BOOL)viewerMode {
  return _current == kLevelCount + 2;
}

- (int)frameCount {
  if ([self fxMode]) return nt_demo_fx_frame_count(_fxs[_fx]);
  return [self sceneMode] || [self viewerMode] ? nt_demo_scene_frame_count(_scenes[_scene])
                          : nt_demo_level_frame_count(_levels[_current]);
}

- (void)pickScene {
  _scene = (int)_scenePicker.selectedSegmentIndex;
  [self pickLevel];
}

// A command on the scene's xsheet, at the frame on the screen
- (void)edit:(UIButton *)button {
  char message[512];
  const int done = nt_demo_scene_edit(_scenes[_scene], (NtDemoEdit)button.tag, _frame, message,
                                      sizeof message);
  const int last       = std::max(0, [self frameCount] - 1);
  _slider.maximumValue = last;
  _frame               = std::min(_frame, last);
  _slider.value        = _frame;
  _editNote = done ? nil
                   : [NSString stringWithFormat:@"%@: %@", button.currentTitle,
                                                message[0] ? @(message) : @"nothing to do"];
  [self drawFrame];
}

- (void)showFx:(int)fx frame:(int)frame {
  _picker.selectedSegmentIndex   = kLevelCount + 1;
  _fxPicker.selectedSegmentIndex = std::min(std::max(0, fx), kFxCount - 1);
  [self pickFx];
  _slider.value = frame;
  [self pickFrame];
}

- (void)pickFx {
  _fx = (int)_fxPicker.selectedSegmentIndex;
  [self pickLevel];
}

- (void)pickLevel {
  _current = (int)_picker.selectedSegmentIndex;
  _scenePicker.hidden = ![self sceneMode] && ![self viewerMode];
  _overlays.hidden    = ![self viewerMode];
  _viewer.hidden      = ![self viewerMode];
  _scroll.hidden      = [self viewerMode];
  _edits.hidden       = ![self sceneMode];
  _editNote           = nil;
  _fxPicker.hidden     = ![self fxMode];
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
  _frame    = frame;
  _editNote = nil;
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
  if ([self fxMode]) {
    [self drawFxFrame];
    return;
  }
  if ([self sceneMode]) {
    [self drawSceneFrame];
    return;
  }
  if ([self viewerMode]) {
    [self drawViewerFrame];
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
  [self show:image in:_imageView];
}

- (void)show:(const NtDemoImage &)image in:(UIImageView *)view {
  CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
  CGContextRef bitmap = CGBitmapContextCreate(
      image.pixels, image.width, image.height, 8, image.bytes_per_row, rgb,
      kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
  CGImageRef cg = CGBitmapContextCreateImage(bitmap);
  view.image = [UIImage imageWithCGImage:cg];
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
  char sheet[512];
  nt_demo_scene_describe(scene, _frame, sheet, sizeof sheet);
  _info.text = [_info.text stringByAppendingFormat:@"\n%@", @(sheet)];
  if (_editNote) _info.text = [_info.text stringByAppendingFormat:@"\n%@", _editNote];
}

// The scene as a viewer shows it, at the pixels of the screen, drawn again
// for every step of a gesture: by the core, on the CPU.
- (void)drawViewerFrame {
  NtDemoScene *scene  = _scenes[_scene];
  const CGFloat pixel = UIScreen.mainScreen.scale;
  const CGSize box    = _viewer.bounds.size;
  if (!scene || box.width <= 0 || box.height <= 0) return;
  NtDemoImage image;
  if (!nt_demo_viewer_render(scene, _frame, &_view, (int)std::lround(box.width * pixel),
                             (int)std::lround(box.height * pixel), &image)) {
    _info.text = [NSString stringWithFormat:@"%@: frame %d could not be drawn", kScenes[_scene],
                                            _frame + 1];
    return;
  }
  [self show:image in:_viewer];
  _info.text = [NSString
      stringWithFormat:@"%@  ·  viewer  ·  frame %d/%d  ·  %dx%d px  ·  zoom %.0f%%  ·  %.1f ms",
                       kScenes[_scene], _frame + 1, nt_demo_scene_frame_count(scene), image.width,
                       image.height, 100 * _view.zoom, image.milliseconds];
  nt_demo_image_free(&image);
}

- (int *)overlay:(NSInteger)index {
  int *const all[] = {&_view.table, &_view.color_card, &_view.camera, &_view.safe_areas,
                      &_view.field_guide, &_view.view_3d};
  return all[index];
}

- (void)markOverlays {
  for (UIButton *button in _overlays.arrangedSubviews)
    button.tintColor =
        *[self overlay:button.tag] ? UIColor.systemBlueColor : UIColor.systemGrayColor;
}

- (void)toggleOverlay:(UIButton *)button {
  int *shown = [self overlay:button.tag];
  *shown     = !*shown;
  [self markOverlays];
  [self drawFrame];
}

// In the 3D view one finger turns it, as the desktop's middle button.
- (void)panViewer:(UIPanGestureRecognizer *)pan {
  const CGPoint by    = [pan translationInView:_viewer];
  if (_view.view_3d && pan.numberOfTouches < 2) {
    _view.phi   = std::min(std::max(_view.phi + 0.25 * by.x, -90.0), 90.0);
    _view.theta = std::min(std::max(_view.theta + 0.25 * by.y, 0.0), 90.0);
    [pan setTranslation:CGPointZero inView:_viewer];
    [self drawFrame];
    return;
  }
  const CGFloat pixel = UIScreen.mainScreen.scale;
  _view.pan_x += by.x * pixel;
  _view.pan_y -= by.y * pixel;
  [pan setTranslation:CGPointZero inView:_viewer];
  [self drawFrame];
}

// What is between the fingers stays there.
- (void)pinchViewer:(UIPinchGestureRecognizer *)pinch {
  const double zoom   = std::min(std::max(_view.zoom * pinch.scale, 0.05), 40.0);
  const double by     = zoom / _view.zoom;
  const CGPoint at    = [pinch locationInView:_viewer];
  const CGFloat pixel = UIScreen.mainScreen.scale;
  const double x      = (at.x - CGRectGetMidX(_viewer.bounds)) * pixel;
  const double y      = (CGRectGetMidY(_viewer.bounds) - at.y) * pixel;
  _view.pan_x         = x + (_view.pan_x - x) * by;
  _view.pan_y         = y + (_view.pan_y - y) * by;
  _view.zoom          = zoom;
  pinch.scale         = 1;
  [self drawFrame];
}

- (void)resetViewer {
  _view.zoom  = 1;
  _view.pan_x = _view.pan_y = 0;
  _view.phi   = 30;
  _view.theta = 20;
  [self drawFrame];
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)one
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other {
  return one.view == _viewer && other.view == _viewer;
}

// --show-viewer <scene>, --show-viewer-3d <scene>: starts in the viewer (for
// a screenshot)
- (void)showViewer:(int)scene in3d:(BOOL)in3d {
  _scenePicker.selectedSegmentIndex = std::min(std::max(0, scene), kSceneCount - 1);
  _picker.selectedSegmentIndex      = kLevelCount + 2;
  _view.safe_areas = _view.field_guide = 1;
  _view.view_3d    = in3d;
  if (in3d) _view.zoom = 0.4;
  [self markOverlays];
  [self pickScene];
}

// --dump-viewer <folder>: the pictures of test_viewer_picture.cpp, for the
// comparison with the desktop (<scene>_<view>.bgra)
- (void)dumpViewerTo:(NSString *)folder {
  [NSFileManager.defaultManager createDirectoryAtPath:folder
                          withIntermediateDirectories:YES
                                           attributes:nil
                                                error:nil];
  const struct {
    NSString *name;
    NtDemoView view;
  } views[] = {{@"fit", {1, 0, 0, 1, 1, 1, 1, 1}},
               {@"in", {3.5, 120, -35.5, 1, 1, 1, 1, 1}},
               {@"out", {0.3, -60, 20, 1, 0, 1, 0, 0}}};
  for (int i = 0; i < kDumpedSceneCount; ++i)
    for (const auto &v : views) {
      NtDemoImage image;
      if (!nt_demo_viewer_render(_scenes[i], 0, &v.view, 640, 360, &image)) continue;
      NSString *name = [NSString stringWithFormat:@"%@_%@.bgra", kScenes[i], v.name];
      [[NSData dataWithBytes:image.pixels length:(NSUInteger)image.bytes_per_row * image.height]
          writeToFile:[folder stringByAppendingPathComponent:name]
           atomically:YES];
      nt_demo_image_free(&image);
    }
}

// A scene's frame with its effects, rendered at the camera's resolution. The
// engine handles the main thread's events while it renders: a touch in the
// meantime may ask for another frame, which is drawn after this one.
- (void)drawFxFrame {
  if (_rendering) {
    _renderAgain = YES;
    return;
  }
  _rendering = YES;
  do {
    _renderAgain = NO;
    const int fx = _fx, frame = _frame;
    NtDemoFxScene *scene = _fxs[fx];
    NSString *name       = kFx[fx].scene;
    if (!scene) {
      _imageView.image = nil;
      _info.text       = [NSString stringWithFormat:@"%@: could not be opened", name];
      continue;
    }
    NtDemoImage image;
    char warnings[1024];
    if (!nt_demo_fx_render(scene, frame, &image, warnings, sizeof warnings)) {
      _info.text = [NSString
          stringWithFormat:@"%@: frame %d could not be rendered: %s", name, frame + 1, warnings];
      continue;
    }
    if ([self fxMode]) {
      [self show:image];
      NSString *what =
          fx == 2 && frame < kSweepCount ? [@"  ·  " stringByAppendingString:kSweep[frame]] : @"";
      NSString *text =
          [NSString stringWithFormat:@"%@%@  ·  render  ·  frame %d/%d  ·  %dx%d px  ·  %.1f ms",
                                     name, what, frame + 1, nt_demo_fx_frame_count(scene),
                                     image.width, image.height, image.milliseconds];
      if (warnings[0]) text = [text stringByAppendingFormat:@"\n⚠️ %s", warnings];
      _info.text = text;
    }
    nt_demo_image_free(&image);
  } while (_renderAgain && [self fxMode]);
  _rendering = NO;
  if (_renderAgain) [self drawFrame];
}

// --dump-fx <folder>: every frame of the scenes with effects, for the
// comparison with the desktop (<scene>_<frame from 1>.bgra)
- (void)dumpFxTo:(NSString *)folder {
  [NSFileManager.defaultManager createDirectoryAtPath:folder
                          withIntermediateDirectories:YES
                                           attributes:nil
                                                error:nil];
  for (int i = 0; i < kFxCount; ++i) {
    const int count = nt_demo_fx_frame_count(_fxs[i]);
    for (int frame = 0; frame < count; ++frame) {
      NtDemoImage image;
      char warnings[1024];
      if (!nt_demo_fx_render(_fxs[i], frame, &image, warnings, sizeof warnings)) {
        NSLog(@"dump: %@ frame %d: %s", kFx[i].scene, frame + 1, warnings);
        continue;
      }
      NSString *name = [NSString stringWithFormat:@"%@_%d", kFx[i].scene, frame + 1];
      NSString *path = [folder stringByAppendingPathComponent:name];
      if (warnings[0])
        [[NSString stringWithUTF8String:warnings] writeToFile:[path stringByAppendingString:@".txt"]
                                                   atomically:YES
                                                     encoding:NSUTF8StringEncoding
                                                        error:nil];
      [[NSData dataWithBytes:image.pixels length:(NSUInteger)image.bytes_per_row * image.height]
          writeToFile:[path stringByAppendingString:@".bgra"]
           atomically:YES];
      nt_demo_image_free(&image);
    }
  }
  // the script waits for it
  [@"" writeToFile:[folder stringByAppendingPathComponent:@"done"]
        atomically:YES
          encoding:NSUTF8StringEncoding
             error:nil];
}

// --dump-camstand <folder>: frames of the scenes, for the comparison with
// the desktop (<scene>_<frame>_<width>x<height>.bgra)
- (void)dumpCamstandTo:(NSString *)folder {
  [NSFileManager.defaultManager createDirectoryAtPath:folder
                          withIntermediateDirectories:YES
                                           attributes:nil
                                                error:nil];
  for (int i = 0; i < kDumpedSceneCount; ++i) {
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
  if ([self fxMode]) return;  // rendered at the camera's resolution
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
  at = [args indexOfObject:@"--dump-viewer"];
  if (at != NSNotFound && at + 1 < args.count) {
    [controller loadViewIfNeeded];
    [controller dumpViewerTo:args[at + 1]];
    exit(0);
  }
  for (NSString *flag in @[ @"--show-viewer", @"--show-viewer-3d" ]) {
    at = [args indexOfObject:flag];
    if (at != NSNotFound && at + 1 < args.count) {
      [controller loadViewIfNeeded];
      [controller showViewer:args[at + 1].intValue in3d:[flag hasSuffix:@"3d"]];
    }
  }
  at = [args indexOfObject:@"--dump-fx"];
  if (at != NSNotFound && at + 1 < args.count) {
    [controller loadViewIfNeeded];
    [controller dumpFxTo:args[at + 1]];
    exit(0);
  }
  if ([args containsObject:@"--show-licences"])  // for a screenshot
    dispatch_async(dispatch_get_main_queue(), ^{ [controller showLicences]; });
  // --show-fx <scene> <frame>: starts there (for a screenshot)
  at = [args indexOfObject:@"--show-fx"];
  if (at != NSNotFound && at + 2 < args.count) {
    [controller loadViewIfNeeded];
    [controller showFx:args[at + 1].intValue frame:args[at + 2].intValue];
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
