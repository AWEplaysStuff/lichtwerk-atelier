#pragma once
#include "EffectCheck.h"
namespace atelier {
static int proof(NSArray<NSString *> *args) {
  if (!loadCatalog()) return 1;
  if ([args[1] isEqual:@"--effects"])return effects(args);
  Edit edit;edit.choose(0);
  if ([args[1] isEqual:@"--render"] && (args.count==4||args.count==5)) {
    if(args.count==5){
      auto id=[[catalog valueForKey:@"name"] indexOfObject:args[4]];
      if(id>=catalog.count)return 4;
      edit.choose((int)id);
    }
    auto from=[NSURL fileURLWithPath:args[2]],to=[NSURL fileURLWithPath:args[3]];
    int n=0;
    LW::Movie original;
    if(!original.open(from))return 5;
    auto first=original.read(0);if(!first)return 6;
    auto expected=edit.render(*first);
    auto msg=writeMovie(from,to,[&](const Preview &p){
      auto f=edit.render(p);
      if(!n++){
        assert(f.size()==expected.size());
        for(size_t i=0;i<f.size();i++)assert(hi(f[i]-expected[i])==0&&lo(f[i]-expected[i])==0);
        NSLog(@"Erstes Bild vor Kompression identisch, %d × %d",p.w,p.h);
      }
      return f;
    },[](double){return true;});
    NSLog(@"%d Bilder · %@",n,msg?:@"OK");return msg?1:0;
  }
  if (![args[1] isEqual:@"--proof"] || args.count<3)return 1;
  int count=int(args.count)-2;
  int w=1840,h=112+count*208;
  auto rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  NSAffineTransform *transform=[NSAffineTransform transform];
  [transform translateXBy:0 yBy:h];[transform scaleXBy:1 yBy:-1];[transform concat];
  NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:NSGraphicsContext.currentContext.CGContext flipped:YES];
  box({0,0,double(w),double(h)},bg);
  for(int j=0;j<4;j++)text(@[@"Neutral  ·  Rec.709",@"Teal & Orange   /   50 %",@"Goldene Stunde   /   50 %",@"Portra 400   /   50 %"][j],
    {20.+452*j,23,430,46},23,j?key:ink,.38);
  for(int i=0;i<count;i++)@autoreleasepool{
    S file=args[2+i];
    LW::Movie m;
    if(!m.open([NSURL fileURLWithPath:file]))return 2;
    auto p=m.read([file containsString:@"134349"]?37.:m.duration*.43);
    if(!p)return 3;
    auto clip=LW::reduce(*p,756);
    auto small=LW::reduce(clip,224);
    for(int id=0;id<18;id++) {
      edit.choose(id);
      for(auto c:edit.render(small))assert(isfinite(c.r+c.g+c.b) && lo(c)>=0 && hi(c)<=1);
    }
    for(int j=0;j<4;j++){
      int id[]={0,0,1,8};edit.choose(id[j]);
      auto pixels=j?edit.render(clip):clip.neutral(0);
      auto image=LW::display(pixels,clip.w,clip.h);
      R r={20.+452*j,83.+208*i,442,198};
      double k=min(442./clip.w,198./clip.h);
      picture(image,{NSMidX(r)-k*clip.w/2,NSMidY(r)-k*clip.h/2,k*clip.w,k*clip.h},3);
    }
    NSLog(@"%@  %d × %d",file.lastPathComponent,p->w,p->h);
  }
  [[rep representationUsingType:NSBitmapImageFileTypeJPEG properties:@{NSImageCompressionFactor:@.95}] writeToFile:@"Atelier-13-Clips.jpg" atomically:YES];
  return 0;
}
}
