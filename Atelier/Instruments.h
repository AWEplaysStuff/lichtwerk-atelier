#pragma once
#include "Library.h"
#include "Rotary.h"
namespace atelier {
inline void line(double x,double y,double u,double v,int c,double width=1,float alpha=1) {
  auto p=[NSBezierPath bezierPath];[p moveToPoint:{x,y}];[p lineToPoint:{u,v}];
  p.lineWidth=width;[color(c,alpha) setStroke];[p stroke];
}
inline void dot(double x,double y,double r,bool active=false) {
  box({x-r-2,y-r-2,2*r+4,2*r+4},bg,r+2,.85);
  box({x-r,y-r,2*r,2*r},active?key:ink,r);
  if(r>6)box({x-2,y-2,4,4},bg,2);
}
inline float shotKelvin=0;  // the open photo's white balance as shot
inline S valueText(int d,float value) {
  if(d==RawTemp && shotKelvin>0)return [NSString stringWithFormat:@"%.0f K",shotKelvin*exp2f(value*.01f)];
  if(d==RawTint && value)return [NSString stringWithFormat:@"%@ %.0f",value<0?@"Grün":@"Magenta",fabsf(value)];
  if(d==RawExposure)return [NSString stringWithFormat:@"%+.2f EV",value];
  if(d==Exposure)return [NSString stringWithFormat:@"%+.2f EV",value];
  if(d==GrainScale)return [NSString stringWithFormat:@"%.2f px",value];
  if(d==HaloRadius||d==ScatterRadius)return [NSString stringWithFormat:@"%.0f px",value];
  if(d==HaloHue)return [NSString stringWithFormat:@"%@ %.0f",value<20?@"Rot":value<40?@"Rotorange":value<65?@"Orange":value<85?@"Goldorange":@"Gold",value];
  if(d==Crisp && value)return [NSString stringWithFormat:@"%@ %.0f",value<0?@"Weich":@"Scharf",fabsf(value)];
  if(d==Density && value)return [NSString stringWithFormat:@"%@ %.0f",value<0?@"Blass":@"Kräftig",fabsf(value)];
  if(controls[d].low<0){
    if(value==0)return @"Neutral";
    if(d==Warmth||d==TintAxis)
      return [NSString stringWithFormat:@"%@ %.0f",d==Warmth?(value<0?@"Kühl":@"Warm"):(value<0?@"Grün":@"Magenta"),fabsf(value)];
    return [NSString stringWithFormat:@"%+.0f",value];
  }
  return [NSString stringWithFormat:@"%.0f %%",value];
}
inline void graph(R r,const Edit &edit,const Image &image) {
  double x=r.origin.x,y=r.origin.y,w=r.size.width,h=r.size.height;
  box(r,bg,9);
  [NSGraphicsContext saveGraphicsState];[path(r,9) addClip];
  for(int j=1;j<=3;j++){
    line(x,y+h*j/4,x+w,y+h*j/4,control);
    line(x+w*j/4,y,x+w*j/4,y+h,control);
  }
  auto &bins=image.bins;
  float peak=max(1.f,*max_element(bins.begin(),bins.end()));
  for(int i=0;i<96;i++){
    double height=(h-14)*bins[i]/peak;
    box({x+i*w/96,y+h-height,w/96-.4,height},0x495057);
  }
  line(x,y+h,x+w,y,0x939599,1,.6);
  auto p=[NSBezierPath bezierPath];
  for(int i=0;i<=100;i++){
    float q=i*.01f;
    float f=atelierLight::knee(edit.curve(q),edit.v[Shoulder]*.01f);
    NSPoint pos={x+w*q,y+h*(1-f)};
    if(!i)[p moveToPoint:pos];else [p lineToPoint:pos];
  }
  [color(key) setStroke];p.lineWidth=2;[p stroke];
  for(float q:{.25f,.75f}){
    float f=atelierLight::knee(edit.curve(q),edit.v[Shoulder]*.01f);
    dot(x+q*w,y+h*(1-f),6.5,true);
  }
  [NSGraphicsContext restoreGraphicsState];
  strokeBox(r,border,9);
}
inline NSPoint brightEdge(const Preview &p,int mode){
  // Sample the neutral image. The loupe stays in place while the grade changes.
  int d=max(1,min(p.w,p.h)/52);
  float best=-1;
  NSPoint point={.5,.5};
  auto at=[&](int x,int y){return yof(base(p.pixels[x+y*p.w],mode));};
  for(int j=d;j<p.h-d;j+=d)for(int i=d;i<p.w-d;i+=d){
    float l=at(i,j);
    if(l<.55f)continue;
    float low=min({at(i-d,j),at(i+d,j),at(i,j-d),at(i,j+d)});
    float score=l*l*(.25f+l-low);
    if(score>best){best=score;point={(i+.5)/p.w,(j+.5)/p.h};}
  }
  return point;
}
inline void drawPad(R r,int type,const Edit &edit,NSImage *detail,NSPoint spot,int srcW,int srcH){
  auto v=edit.v;
  double x=r.origin.x,y=r.origin.y,w=r.size.width,h=r.size.height;
  box(r,bg,10);
  [NSGraphicsContext saveGraphicsState];[path(r,10) addClip];
  double a,b;
  if(type==Balance){
    a=.5+v[Warmth]/200.;b=.5-v[TintAxis]/200.;
    auto grad=[[NSGradient alloc] initWithColors:@[color(0x35688b),color(0x494850),color(0xa87242)]];
    [grad drawInRect:r angle:0];
    auto tint=[[NSGradient alloc]initWithColors:@[color(0x99336f,.59),color(0x111215,0),color(0x287457,.67)]];
    [tint drawInRect:r angle:90];
    for(int i=1;i<12;i++)for(int j=1;j<8;j++)
      box({x+w*i/12-1,y+h*j/8-1,2,2},ink,1,.32);
    text(@"Magenta",{x,y+3,w,18},11,ink,.25,NSTextAlignmentCenter);
    text(@"Grün",{x,y+h-22,w,18},11,ink,.25,NSTextAlignmentCenter);
    text(@"Kühl",{x+10,y,42,h},11,ink,.25);
    text(@"Warm",{x+w-50,y,40,h},11,ink,.25,NSTextAlignmentRight);
  }else{
    bool halo=type==HaloPad;
    a=halo?v[HaloHue]*.01:(v[GrainScale]-.5)/3.5;
    b=1-v[halo?Glow:Dust]*.01;
    double zoom=max({halo?1.:1.65,w/srcW,h/srcH});
    double iw=srcW*zoom,ih=srcH*zoom;
    double xx=clamp(w/2-spot.x*iw,w-iw,0.),yy=clamp(h/2-spot.y*ih,h-ih,0.);
    if(!detail)materialField(r,halo);
    else [detail drawInRect:{x+xx,y+yy,iw,ih} fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
    for(int i=0;i<2;i++){
      R tag={i?x+w-58:x+8,y+h-30,50,21};box(tag,bg,5,.82);
      text(halo?(i?@"Gold":@"Rot"):(i?@"Grob":@"Fein"),tag,11,ink,.3,NSTextAlignmentCenter);
    }
    if(halo){
      auto grad=[[NSGradient alloc]initWithStartingColor:color(0xff4529) endingColor:color(0xffd874)];
      [grad drawInRect:{x,y+h-4,w,4} angle:0];
    }
    R tag={x+w/2-36,y+7,72,20};box(tag,bg,5,.72);
    text(halo?@"Stärker ↑":@"Mehr ↑",tag,11,ink,.25,NSTextAlignmentCenter);
  }
  [NSGraphicsContext restoreGraphicsState];
  strokeBox(r,border,9);
  line(x+a*w,y,x+a*w,y+h,bg,2,.35);
  line(x,y+b*h,x+w,y+b*h,bg,2,.35);
  line(x+a*w,y,x+a*w,y+h,ink,1,.64);
  line(x,y+b*h,x+w,y+b*h,ink,1,.52);
  dot(x+a*w,y+b*h,7.5,true);
}
inline void track(int d,R r,double u,bool hot) {
  double x=r.origin.x,y=NSMidY(r),w=r.size.width;
  bool signedValue=controls[d].low<0;
  if(d==Exposure||d==Strength) {
    for(int j=0;j<=60;j++){
      double height=j%15==0?16:j%5==0?11:6;
      box({x+w*j/60.-.75,y-height/2,1.5,height},0x64666b,.7);
    }
  } else if(d==Shoulder||d==Contrast||d==Depth||d==Crisp||d==Edges){
    auto ramp=[&](int from,int to,double y0,double height){
      auto g=[[NSGradient alloc] initWithStartingColor:color(from) endingColor:color(to)];
      [g drawInRect:{x,y0,w,height} angle:0];
    };
    [NSGraphicsContext saveGraphicsState];
    [path({x,y-4,w,8},4) addClip];
    if(d==Shoulder)ramp(0xfffcf4,0xb7b2ac,y-4,8);
    else if(d==Edges)ramp(0xc2c3c4,0x343638,y-4,8);
    else if(d==Contrast){
      ramp(0x838486,0xeaecef,y-4,4);
      ramp(0x838486,0x373a40,y,4);
    }else{
      ramp(0x55585e,0x393d43,y-4,8);
      for(int j=0;j<52;j++){
        float f=j/51.f,t=d==Depth?.5f+.5f*sinf(j*.53f):(j%4<2?1.f:0.f);
        double h=2+6*t*f;
        box({x+j*w/52,y-h/2,w/52+.1,h},ink,0,.24+.57*f);
      }
    }
    [NSGraphicsContext restoreGraphicsState];
  } else if(d==HaloRadius||d==ScatterRadius||d==Scatter){
    int col=d==HaloRadius?key:ink;
    auto halo=[[NSGradient alloc] initWithColors:@[color(col,.85),color(col,.36),color(col,0)]];
    box({x,y-1,w,2},0x43464b,1);
    for(int j=0;j<13;j++){
      NSPoint center={x+2+j*(w-4)/12,y};
      [halo drawFromCenter:center radius:0 toCenter:center radius:d==Scatter?7:2+9.*j/12 options:0];
      if(d==Scatter)box({center.x-6,center.y-7,12,14},panel,0,.9*(1-j/12.));
    }
  } else if(d==Density||d==HaloCut||d==GrainColor||d==Skin){
    auto ramp=[[NSGradient alloc]initWithStartingColor:color(0x555861)
        endingColor:color(d==HaloCut?0xeeeeee:0xe49965)];
    [ramp drawInBezierPath:path({x,y-3,w,6},3) angle:0];
  } else {
    box({x,y-1.6,w,3.2},0x4d5056,2);
  }
  double origin=signedValue?.5:0;
  if(d==Exposure||d==Strength||d==Reference)
    box({x+min(origin,u)*w,y-1.6,abs(u-origin)*w,3.2},key,2);
  if(signedValue)box({x+w*.5-.5,y-6,1,12},ink);
  if(hot)box({x+w*u-11,y-11,22,22},key,11,.17);
  dot(x+w*u,y,hot?7:5.7,d==Strength||hot);
}
}
