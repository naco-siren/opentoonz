#import "nticons.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// NSImage reads no SVG in macOS 12. These files are simple: paths of straight
// lines and curves, circles and rectangles in groups, each with a matrix, and
// what they are filled and drawn with as a style. Only this is read. What is
// not understood gives no picture at all, rather than half of one.

namespace {

struct Look {
  bool isFilled = true, isDrawn = false, isEvenOdd = false;
  CGFloat fillAlpha = 1, width = 1, miter = 4;
  CGLineCap cap   = kCGLineCapButt;
  CGLineJoin join = kCGLineJoinMiter;
};

struct State {
  CGAffineTransform matrix = CGAffineTransformIdentity;
  Look style;
};

struct Shape {
  State state;
  id path;  // a CGPath
};

std::vector<double> numbersIn(const char *text) {
  std::vector<double> numbers;
  while (*text) {
    char *end;
    const double number = std::strtod(text, &end);
    if (end == text)
      ++text;
    else
      numbers.push_back(number), text = end;
  }
  return numbers;
}

double numberIn(NSDictionary<NSString *, NSString *> *attributes, NSString *name) {
  return attributes[name].doubleValue;
}

CGMutablePathRef pathOf(const char *d) {
  CGMutablePathRef path = CGPathCreateMutable();
  char what             = 0;
  while (d && *d) {
    if (std::isspace((unsigned char)*d) || *d == ',') {
      ++d;
      continue;
    }
    if (std::isalpha((unsigned char)*d)) {
      what = *d++;
      if (what == 'Z' || what == 'z') CGPathCloseSubpath(path);
      continue;
    }
    // the numbers of one step; more of them are more steps of the same kind
    const char kind = char(std::toupper((unsigned char)what));
    const int count = kind == 'M' || kind == 'L' ? 2 : kind == 'C' ? 6 : 0;
    CGPoint p[3];
    const CGPoint from = std::islower((unsigned char)what) && !CGPathIsEmpty(path)
                             ? CGPathGetCurrentPoint(path)
                             : CGPointZero;
    bool isRead        = count > 0;
    for (int i = 0; isRead && i < count; ++i) {
      while (std::isspace((unsigned char)*d) || *d == ',') ++d;
      char *end;
      const double number               = std::strtod(d, &end);
      isRead                            = end != d;
      d                                 = end;
      (i % 2 ? p[i / 2].y : p[i / 2].x) = number + (i % 2 ? from.y : from.x);
    }
    if (!isRead) {
      CGPathRelease(path);
      return nullptr;
    }
    if (kind == 'M') {
      CGPathMoveToPoint(path, nullptr, p[0].x, p[0].y);
      what = what == 'M' ? 'L' : 'l';
    } else if (kind == 'L')
      CGPathAddLineToPoint(path, nullptr, p[0].x, p[0].y);
    else
      CGPathAddCurveToPoint(path, nullptr, p[0].x, p[0].y, p[1].x, p[1].y, p[2].x, p[2].y);
  }
  return path;
}

void read(NSString *text, Look &style) {
  for (NSString *one in [text componentsSeparatedByString:@";"]) {
    const NSRange colon = [one rangeOfString:@":"];
    if (colon.location == NSNotFound) continue;
    NSCharacterSet *spaces = NSCharacterSet.whitespaceAndNewlineCharacterSet;
    NSString *name = [[one substringToIndex:colon.location] stringByTrimmingCharactersInSet:spaces];
    NSString *value =
        [[one substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:spaces];
    // (it becomes a stencil: which colour it has does not matter)
    if ([name isEqualToString:@"fill"])
      style.isFilled = ![value isEqualToString:@"none"];
    else if ([name isEqualToString:@"fill-opacity"])
      style.fillAlpha = value.doubleValue;
    else if ([name isEqualToString:@"fill-rule"])
      style.isEvenOdd = [value isEqualToString:@"evenodd"];
    else if ([name isEqualToString:@"stroke"])
      style.isDrawn = ![value isEqualToString:@"none"];
    else if ([name isEqualToString:@"stroke-width"])
      style.width = value.doubleValue;
    else if ([name isEqualToString:@"stroke-miterlimit"])
      style.miter = value.doubleValue;
    else if ([name isEqualToString:@"stroke-linecap"])
      style.cap = [value isEqualToString:@"round"]    ? kCGLineCapRound
                  : [value isEqualToString:@"square"] ? kCGLineCapSquare
                                                      : kCGLineCapButt;
    else if ([name isEqualToString:@"stroke-linejoin"])
      style.join = [value isEqualToString:@"round"]   ? kCGLineJoinRound
                   : [value isEqualToString:@"bevel"] ? kCGLineJoinBevel
                                                      : kCGLineJoinMiter;
  }
}

}  // namespace

@interface NTIconReader : NSObject <NSXMLParserDelegate>
@end

@implementation NTIconReader {
@public
  std::vector<State> _states;
  std::vector<Shape> _shapes;
}

- (void)parser:(NSXMLParser *)parser
    didStartElement:(NSString *)element
       namespaceURI:(NSString *)uri
      qualifiedName:(NSString *)name
         attributes:(NSDictionary<NSString *, NSString *> *)attributes {
  State state = _states.empty() ? State() : _states.back();
  if (NSString *style = attributes[@"style"]) read(style, state.style);
  if (NSString *transform = attributes[@"transform"]) {
    const std::vector<double> m = numbersIn(transform.UTF8String);
    if (![transform hasPrefix:@"matrix("] || m.size() != 6) return [parser abortParsing];
    state.matrix = CGAffineTransformConcat(
        CGAffineTransformMake(m[0], m[1], m[2], m[3], m[4], m[5]), state.matrix);
  }
  _states.push_back(state);

  CGPathRef path = nullptr;
  if ([element isEqualToString:@"path"])
    path = pathOf(attributes[@"d"].UTF8String);
  else if ([element isEqualToString:@"circle"]) {
    const double r = numberIn(attributes, @"r");
    path           = CGPathCreateWithEllipseInRect(
        CGRectMake(numberIn(attributes, @"cx") - r, numberIn(attributes, @"cy") - r, 2 * r, 2 * r),
        nullptr);
  } else if ([element isEqualToString:@"rect"])
    path = CGPathCreateWithRect(
        CGRectMake(numberIn(attributes, @"x"), numberIn(attributes, @"y"),
                   numberIn(attributes, @"width"), numberIn(attributes, @"height")),
        nullptr);
  else if ([element isEqualToString:@"g"] || [element isEqualToString:@"svg"])
    return;
  if (!path) return [parser abortParsing];
  _shapes.push_back({state, CFBridgingRelease(path)});
}

- (void)parser:(NSXMLParser *)parser
    didEndElement:(NSString *)element
     namespaceURI:(NSString *)uri
    qualifiedName:(NSString *)name {
  _states.pop_back();
}

@end

NSImage *ntIconOfSVG(NSData *svg, CGFloat side) {
  NSXMLParser *parser  = [[NSXMLParser alloc] initWithData:svg];
  NTIconReader *reader = [[NTIconReader alloc] init];
  parser.delegate      = reader;
  if (![parser parse] || reader->_shapes.empty()) return nil;
  // drawn anew for each size and screen
  NSImage *image = [NSImage imageWithSize:NSMakeSize(side, side)
                                  flipped:YES
                           drawingHandler:^BOOL(NSRect rect) {
                             CGContextRef c = NSGraphicsContext.currentContext.CGContext;
                             CGContextScaleCTM(c, rect.size.width / side, rect.size.height / side);
                             for (const Shape &shape : reader->_shapes) {
                               const Look &style    = shape.state.style;
                               const CGPathRef path = (__bridge CGPathRef)shape.path;
                               CGContextSaveGState(c);
                               CGContextConcatCTM(c, shape.state.matrix);
                               if (style.isFilled && style.fillAlpha > 0) {
                                 CGContextSetGrayFillColor(c, 0, style.fillAlpha);
                                 CGContextAddPath(c, path);
                                 if (style.isEvenOdd)
                                   CGContextEOFillPath(c);
                                 else
                                   CGContextFillPath(c);
                               }
                               if (style.isDrawn) {
                                 CGContextSetGrayStrokeColor(c, 0, 1);
                                 CGContextSetLineWidth(c, style.width);
                                 CGContextSetLineCap(c, style.cap);
                                 CGContextSetLineJoin(c, style.join);
                                 CGContextSetMiterLimit(c, style.miter);
                                 CGContextAddPath(c, path);
                                 CGContextStrokePath(c);
                               }
                               CGContextRestoreGState(c);
                             }
                             return YES;
                           }];
  [image setTemplate:YES];  // (template is a word of C++)
  return image;
}

static NSImage *iconIn(NSString *folder, NSString *name, CGFloat side = 20) {
  NSURL *file = [NSBundle.mainBundle URLForResource:name withExtension:@"svg" subdirectory:folder];
  NSData *svg = file ? [NSData dataWithContentsOfURL:file] : nil;
  return svg ? ntIconOfSVG(svg, side) : nil;
}

NSImage *ntToolIcon(NSString *name) { return iconIn(@"icons/tools", name); }
NSImage *ntTimelineIcon(NSString *name) { return iconIn(@"icons/timeline", name); }
NSImage *ntActionIcon(NSString *name) { return iconIn(@"icons/timeline", name, 16); }
