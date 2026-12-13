#pragma once
#include "Paint.h"
namespace atelier {
constexpr double knobWidth=50;
inline bool isRotary(Hit hit,NSPoint p) {
  return hit.action>=Slide && hit.action<Slide+Dials && p.x<NSMinX(hit.r)+knobWidth;
}
inline double angle(double u){return (.75+1.5*u)*M_PI;}
inline void rotary(int d,double x,double y,double u,double home,bool hot,bool held) {
  auto point=[&](double v,double r){return NSPoint{x+r*cos(angle(v)),y+r*sin(angle(v))};};
  auto ring=[&](double start,double end,NSColor *tint,double size){
    if(fabs(start-end)<.0001)return;
    auto arc=[NSBezierPath bezierPath];
    int n=max(1,int(60*abs(end-start)));
    [arc moveToPoint:point(start,17.5)];
    for(int i=1;i<=n;i++)[arc lineToPoint:point(start+(end-start)*i/n,17.5)];
    arc.lineCapStyle=NSLineCapStyleRound;
    arc.lineWidth=size;[tint setStroke];[arc stroke];
  };
  if(hot)box({x-21,y-21,42,42},key,21,.07);
  ring(0,1,color(0x45474d),2.6);
  double origin=controls[d].low<0?.5:0;
  bool cold=d==Exposure||d==Contrast||d==Crisp||d==Density;
  int tint=(cold && u<origin)?0xa4cef5:key;
  ring(origin,u,color(tint),2.7);
  NSPoint ref=point(home,20);
  box({ref.x-1.35,ref.y-1.35,2.7,2.7},ink,1.35,.86);
  double radius=held?12.4:13;
  R circle={x-radius,y-radius,2*radius,2*radius};
  box({x-14,y-13,28,29},0x0b0c0f,14);
  auto surface=[[NSGradient alloc] initWithStartingColor:color(hot?0x65666b:0x505157) endingColor:color(0x26272b)];
  [surface drawInBezierPath:path(circle,radius) angle:90];
  strokeBox(circle,hot?0x76777c:0x5a5b60,radius,.65);
  auto a=point(u,3),b=point(u,10.5);
  auto pointer=[NSBezierPath bezierPath];
  [pointer moveToPoint:a];[pointer lineToPoint:b];pointer.lineWidth=2.2;pointer.lineCapStyle=NSLineCapStyleRound;
  [color(held?tint:ink) setStroke];[pointer stroke];
}
// Fixed coordinates for each field. A given position always means the same thing.
inline void materialField(R r,bool halo) {
  static NSImage *samples[2];
  if(!samples[halo]){
    constexpr int w=600,h=324;
    Frame field(w*h);
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
      float x=i/(w-1.f),amount=1-j/(h-1.f);
      C c;
      if(halo){
        float intensity=powf(amount,1.42f);
        c=C{.105f,.100f,.115f}+C{.90f,.14f+.61f*x,.095f+.19f*x*x}*intensity;
      }else{
        float grain=0;
        // Blend size bands without stretching the noise along either axis.
        for(int k=0;k<6;k++){
          float weight=max(0.f,1.f-abs(5*x-k));
          if(weight>0)grain+=weight*film::grainAt(i,j,1.15f+k*1.35f,37);
        }
        c=rgb(.38f+grain*amount*.95f);
      }
      field[j*w+i]=limit(c);
    }
    samples[halo]=LW::display(field,w,h);
  }
  [samples[halo] drawInRect:r fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
  for(int j=1;j<5;j++)for(int i=1;i<10;i++)
    box({NSMinX(r)+i*r.size.width/10-1,NSMinY(r)+j*r.size.height/5-1,2,2},ink,1,.42);
}
}
