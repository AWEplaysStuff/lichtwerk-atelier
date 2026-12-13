#include "Paint.h"
int main(){@autoreleasepool{
  for(int n:{16,32,128,256,512}) for(int scale:{1,2}){
    int w=n*scale;
    auto rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:w pixelsHigh:w bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    auto t=[NSAffineTransform transform];[t scaleBy:w/1024.];[t concat];
    auto r=atelier::path({87,87,850,850},193);
    auto shade=[[NSGradient alloc] initWithStartingColor:atelier::color(0x121115) endingColor:atelier::color(0x393539)];
    [shade drawInBezierPath:r angle:78];
    atelier::strokeBox({87,87,850,850},0x4e494b,193,5);
    NSAffineTransform *flip=[NSAffineTransform transform];[flip translateXBy:0 yBy:1024];[flip scaleXBy:1 yBy:-1];[flip concat];
    atelier::mark(512,512,573);
    auto name=[NSString stringWithFormat:@"obj/Atelier.iconset/icon_%dx%d%@.png",n,n,scale==1?@"":@"@2x"];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}]writeToFile:name atomically:YES];
  }
}}
