#import "ntslider.h"

@implementation NTSlider
- (void)mouseDown:(NSEvent *)event {
  _isDragging = YES;
  [super mouseDown:event];  // until the button is up
  _isDragging = NO;
  [self sendAction:self.action to:self.target];
}
@end
