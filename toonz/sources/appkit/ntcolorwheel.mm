#import "ntcolorwheel.h"

#import "ntpicture.h"

#include "toonz/viewer/imagepicture.h"

#include <cmath>

@implementation NTColorWheel

- (instancetype)initWithFrame:(NSRect)frame {
  if (!(self = [super initWithFrame:frame])) return nil;
  self.refusesFirstResponder = YES;
  return self;
}

- (BOOL)isFlipped {
  return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  return YES;
}

- (void)setColor:(ColorWheel::Color)color {
  if (color.hue == _color.hue && color.saturation == _color.saturation &&
      color.value == _color.value)
    return;
  _color            = color;
  self.needsDisplay = YES;
}

- (void)setEnabled:(BOOL)isEnabled {
  if (isEnabled == self.enabled) return;
  super.enabled     = isEnabled;
  self.needsDisplay = YES;
}

- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  self.needsDisplay = YES;
}

// In pixels, as it is drawn
- (TDimension)pixels {
  const NSSize size = [self convertSizeToBacking:self.bounds.size];
  return TDimension((int)size.width, (int)size.height);
}

- (void)drawRect:(NSRect)dirty {
  const TDimension size = [self pixels];
  if (size.lx < 8 || size.ly < 8) return;
  TRaster32P pixels(size);
  pixels->clear();
  ImagePicture::RasterSurface surface(pixels);
  const ColorWheel::Layout layout(size);
  const ColorWheel::Color color = _color;
  surface.drawOnCanvas([&](TCanvas &canvas) { layout.draw(canvas, color); });
  if (NSImage *image = ntPicture(pixels, self.bounds.size, self.window))
    [image drawInRect:self.bounds
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:self.enabled ? 1 : 0.3
        respectFlipped:YES
                 hints:nil];
}

- (void)pickAt:(NSEvent *)event in:(ColorWheel::Part)part {
  const NSPoint p      = [self convertPoint:event.locationInWindow fromView:nil];
  const TDimension all = [self pixels];
  const NSSize size    = self.bounds.size;
  const TPoint at((int)std::floor(p.x * all.lx / size.width),
                  (int)std::floor(p.y * all.ly / size.height));
  self.color = ColorWheel::Layout(all).pick(part, at, _color);
  [self sendAction:self.action to:self.target];
}

// (with a loop of its own, as a slider: nothing else is done with the mouse or
// the keys before the button is up)
- (void)mouseDown:(NSEvent *)event {
  if (!self.enabled) return;
  const NSPoint p             = [self convertPoint:event.locationInWindow fromView:nil];
  const TDimension all        = [self pixels];
  const NSSize size           = self.bounds.size;
  const ColorWheel::Part part = ColorWheel::Layout(all).partAt(TPoint(
      (int)std::floor(p.x * all.lx / size.width), (int)std::floor(p.y * all.ly / size.height)));
  if (part == ColorWheel::Part::None) return;
  _isDragging = YES;
  while (event && event.type != NSEventTypeLeftMouseUp) {
    [self pickAt:event in:part];
    event =
        [self.window nextEventMatchingMask:NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp];
  }
  _isDragging = NO;
  [self sendAction:self.action to:self.target];
}

- (NSString *)stringValue {
  return [NSString stringWithFormat:@"%d %d %d", _color.hue, _color.saturation, _color.value];
}
- (id)accessibilityValue {
  return self.stringValue;
}
- (BOOL)isAccessibilityElement {
  return YES;
}
- (NSAccessibilityRole)accessibilityRole {
  return NSAccessibilityColorWellRole;
}

@end
