#pragma once
#include "Paint.h"
namespace atelier {
static int effects(NSArray<NSString *> *args){
  if(args.count!=4)return 1;
  for(float contrast:{-100.f,0.f,100.f})for(float low:{-100.f,100.f})for(float high:{-100.f,100.f}){
    Edit e;e.v[Contrast]=contrast;e.v[Shadows]=low;e.v[Highlights]=high;
    float last=0;
    for(int i=1;i<=4096;i++){
      float next=atelierLight::knee(e.curve(i/4096.f),1);
      assert(next>=last && next<=1);last=next;
    }
  }
  for(int id=0;id<18;id++){
    Edit e;e.choose(id);
    auto a=e.filmSettings();
    assert(fabsf(a.glow-.6f*[catalog[id][@"glow"] floatValue])<.00001f);
    assert(fabsf(a.dust-[catalog[id][@"grain"] floatValue])<.00001f);
    for(float t:{0.f,50.f,100.f}){
      e.v[Strength]=t;e.v[Glow]=50;e.v[Dust]=30;
      auto fp=e.filmSettings();
      assert(fabsf(fp.glow-.3f)<1e-6f && fabsf(fp.dust-.3f)<1e-6f);
    }
  }
  Frame dark(160*96);
  for(int i=0;i<dark.size();i++)dark[i]=rgb(i%2?.15f:.57f);
  Frame before=dark;
  atelierLight::bloom(dark,160,96,1,18);
  for(int i=0;i<dark.size();i++)assert(hi(dark[i]-before[i])<1e-7f && lo(dark[i]-before[i])>-1e-7f);
  for(int y=0;y<96;y++)for(int x=80;x<160;x++)dark[y*160+x]=rgb(1);
  atelierLight::bloom(dark,160,96,1,18);
  assert(dark[79].r>before[79].r && dark[80].r==1);
  assert(atelierLight::knee(.5f,1)==.5f);
  NSLog(@"Weiß bei 100 %% %.3f, Lichtkante %.3f → %.3f",atelierLight::knee(1,1),before[79].r,dark[79].r);
  int w=1536,h=1432;
  auto rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  NSAffineTransform *transform=[NSAffineTransform transform];
  [transform translateXBy:0 yBy:h];[transform scaleXBy:1 yBy:-1];[transform concat];
  NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:NSGraphicsContext.currentContext.CGContext flipped:YES];
  box({0,0,double(w),double(h)},bg);
  mark(50,49,32);text(@"Atelier    /    Licht im Vergleich",{84,23,770,50},29,ink,.38);
  text(@"Teal & Orange  ·  50 %     /     Gleicher Frame je Zeile",{790,23,710,50},20,sub,.2,NSTextAlignmentRight);
  for(int j=0;j<3;j++)@autoreleasepool{
    LW::Movie m;
    if(!m.open([NSURL fileURLWithPath:args[j?3:2]]))return 2;
    auto p=m.read(j?2:37);
    if(!p)return 3;
    auto clip=LW::reduce(*p,1800);
    Edit edit;edit.choose(0);edit.v[Glow]=edit.v[Dust]=edit.v[Edges]=0;
    Frame original;
    for(int i=0;i<2;i++){
      if(j==0)edit.v[Shoulder]=i?85:0;
      if(j==1)edit.v[Scatter]=i?85:0;
      if(j==2){edit.v[Glow]=90;edit.v[HaloHue]=100*i;edit.v[HaloRadius]=16;}
      auto f=edit.render(clip);
      if(!i)original=f;
      else{
        float peak=0;double sum=0;
        for(int k=0;k<f.size();k++){
          C diff=f[k]-original[k];
          float change=max(hi(diff),-lo(diff));
          peak=max(peak,change);sum+=change;
        }
        NSLog(@"Reihe %d Änderung (0…1) Ø %.4f, max %.3f",j+1,sum/f.size(),peak);
        assert(peak>.02f);
      }
      double x=32.+742*i,y=95.+438*j;
      S title=@[@"Weiche Lichter aus",@"Weiche Lichter  ·  85 %",@"Lichtschein aus",@"Lichtschein  ·  85 %   /   18 px",@"Halation  ·  Rot   /   90 %   /   16 px",@"Halation  ·  Gold   /   90 %   /   16 px"][2*j+i];
      text(title,{x,y,724,36},21,i?key:ink,.26);
      int ww=j?790:1448,hh=ww/2;
      int left=clamp(int(clip.w*(j?.583:.5))-ww/2,0,max(0,clip.w-ww));
      int top=max(0,(clip.h-hh)/(j?8:2));
      if(left+ww>clip.w||top+hh>clip.h)return 4;
      Frame crop(ww*hh);
      for(int row=0;row<hh;row++)copy_n(f.begin()+(row+top)*clip.w+left,ww,crop.begin()+row*ww);
      picture(LW::display(crop,ww,hh),{x,y+46,724,362},7);
    }
  }
  return [[rep representationUsingType:NSBitmapImageFileTypeJPEG properties:@{NSImageCompressionFactor:@.98}] writeToFile:@"Atelier-1.3-Lichtvergleich.jpg" atomically:YES]?0:5;
}
}
