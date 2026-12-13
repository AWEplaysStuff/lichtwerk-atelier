#include "engine.h"
#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
@interface LWChoiceTarget : NSObject
- (void)choose:(NSButton *)sender;
@end
@implementation LWChoiceTarget
- (void)choose:(NSButton *)sender {
  [NSApp stopModalWithCode:2000 + sender.tag];
}
@end
static void note(NSString *title, NSString *body) {
  NSAlert *a = [NSAlert new];
  a.messageText = title;
  a.informativeText = body;
  [a runModal];
}
struct Preview {
  int w = 0, h = 0,time=0;
  Frame pixels;
  Frame neutral(int mode) const {
    Frame f = pixels;
    for (auto &c : f)
      c = base(c, mode);
    return f;
  }
  NSImage *image(Grade g) const { return bitmap(process(pixels, w, h, g, 0)); }
  NSImage *bitmap(const Frame &f) const {
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil
                                                pixelsWide:w
                                                pixelsHigh:h
                                             bitsPerSample:8
                                           samplesPerPixel:3
                                                  hasAlpha:NO
                                                  isPlanar:NO
                                            colorSpaceName:NSDeviceRGBColorSpace
                                               bytesPerRow:w * 3
                                              bitsPerPixel:24];
    for (int i = 0; i < w * h; i++)
      for (int j = 0; j < 3; j++)
        rep.bitmapData[i * 3 + j] = roundf(sat(f[i][j]) * 255);
    NSImage *im = [[NSImage alloc] initWithSize:NSMakeSize(w, h)];
    [im addRepresentation:rep];
    return im;
  }
  int gallery(vector<Grade> list, bool variants = false) const {
    NSAlert *a = [NSAlert new];
    a.messageText = variants ? @"LICHTWERK    /    Vier Varianten"
                             : @"LICHTWERK    /    Filmbibliothek";
    a.informativeText = @"Klicke auf ein Bild, um den Look zu übernehmen.   ·  "
                        @" Esc zum Abbrechen";
    [a addButtonWithTitle:@"Abbrechen"];
    a.buttons.firstObject.keyEquivalent = @"\033";
    NSRect screen = NSScreen.mainScreen.visibleFrame;
    int cols = variants ? 2 : 3, rows = variants ? 2 : 4;
    int cw = min(310, int((screen.size.width - 180) / cols)),
        ch = min(176, int((screen.size.height - 210) / rows));
    NSView *grid =
        [[NSView alloc] initWithFrame:NSMakeRect(0, 0, cw * cols, ch * rows)];
    __attribute__((objc_precise_lifetime)) LWChoiceTarget *target =
        [LWChoiceTarget new];
    for (int i = 0; i < list.size(); i++) {
      int x = i % cols * cw, y = (rows - 1 - i / cols) * ch;
      Grade g = list[i];
      g.view = 0;
      NSButton *b = [NSButton buttonWithTitle:@""
                                       target:target
                                       action:@selector(choose:)];
      b.frame = NSMakeRect(x + 4, y + 24, cw - 8, ch - 28);
      b.tag = i;
      b.bordered = NO;
      b.imagePosition = NSImageOnly;
      b.imageScaling = NSImageScaleProportionallyUpOrDown;
      b.image = image(g);
      NSString *label =
          variants ? @[ @"Weicher", @"Kühler", @"Wärmer", @"Kräftiger" ][i]
                   : @(looks[g.index].title);
      [b setAccessibilityLabel:label];
      [grid addSubview:b];
      NSTextField *name = [NSTextField labelWithString:label];
      name.font = [NSFont systemFontOfSize:11 weight:NSFontWeightMedium];
      name.frame = NSMakeRect(x + 4, y + 4, cw - 8, 17);
      name.alignment = NSTextAlignmentCenter;
      [grid addSubview:name];
    }
    a.accessoryView = grid;
    return int([a runModal]) - 2000;
  }
};
static Frame photo(NSURL *url) {
  CGImageSourceRef src =
      CGImageSourceCreateWithURL((__bridge CFURLRef)url, nil);
  if (!src)
    return {};
  NSDictionary *opt = @{
    (__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways : @YES,
    (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform : @YES,
    (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize : @512
  };
  CGImageRef pic = CGImageSourceCreateThumbnailAtIndex(
      src, 0, (__bridge CFDictionaryRef)opt);
  CFRelease(src);
  if (!pic)
    return {};
  int w = CGImageGetWidth(pic), h = CGImageGetHeight(pic);
  vector<unsigned char> data(4 * w * h);
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef ctx = CGBitmapContextCreate(data.data(), w, h, 8, w * 4, cs,
                                           kCGImageAlphaPremultipliedLast |
                                               kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(cs);
  Frame f;
  if (ctx) {
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), pic);
    CGContextRelease(ctx);
    for (int i = 0; i < w * h; i++)
      if (data[4 * i + 3] > 245)
        f.push_back(C{float(data[4 * i]), float(data[4 * i + 1]),
                      float(data[4 * i + 2])} /
                    255.f);
  }
  CGImageRelease(pic);
  return f;
}
static void cube(Grade g, NSURL *url) {
  g.view = 0;
  ostringstream o;
  o << "TITLE \"Lichtwerk SDR\"\nLUT_3D_SIZE 65\n";
  o.precision(8);
  for (int b = 0; b <= 64; b++)
    for (int j = 0; j <= 64; j++)
      for (int r = 0; r <= 64; r++) {
        C c = g.map(C{float(r), float(j), float(b)} / 64.f);
        o << c.r << " " << c.g << " " << c.b << "\n";
      }
  auto s = o.str();
  NSError *err = nil;
  if (![[NSData dataWithBytes:s.data()
                       length:s.size()] writeToURL:url
                                           options:NSDataWritingAtomic
                                             error:&err])
    note(@"Export fehlgeschlagen", err.localizedDescription);
}
