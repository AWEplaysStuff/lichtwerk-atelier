#pragma once
#include <array>
#include "Color.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <QuartzCore/QuartzCore.h>
namespace atelier {
using R=NSRect;
using S=NSString *;
constexpr int bg=0x101113, panel=0x191a1d, key=0xffac78, ink=0xf6f5f1, sub=0xadafb6,
              border=0x323336, control=0x28292d, pale=0xffd0b1;
inline NSColor *color(int hex,float a=1) {
  return [NSColor colorWithSRGBRed:((hex>>16)&255)/255. green:((hex>>8)&255)/255. blue:(hex&255)/255. alpha:a];
}
inline NSBezierPath *path(R r,float rad) {return [NSBezierPath bezierPathWithRoundedRect:r xRadius:rad yRadius:rad];}
inline void box(R r,int c,float rad=0,float a=1){
  [color(c,a) setFill];[path(r,rad) fill];
}
inline void strokeBox(R r,int c,float rad=0,float line=1){
  [color(c) setStroke];auto p=path(r,rad);p.lineWidth=line;[p stroke];
}
inline void text(S str,R r,float size=13,int c=ink,float weight=0,NSTextAlignment align=NSTextAlignmentLeft,bool mono=false){
  if (!str) return;
  auto f=mono ? [NSFont monospacedDigitSystemFontOfSize:size weight:weight] :
                [NSFont systemFontOfSize:size weight:weight];
  auto style=[NSMutableParagraphStyle new];
  style.alignment=align;
  style.lineBreakMode=NSLineBreakByTruncatingTail;
  r.origin.y=round(NSMidY(r)-(f.ascender-f.descender)*.5);
  r.size.height=ceil(f.ascender-f.descender)+3;
  [str drawInRect:r withAttributes:@{NSFontAttributeName:f,NSForegroundColorAttributeName:color(c),NSParagraphStyleAttributeName:style}];
}
inline void icon(S name,double x,double y,double pt,int c=ink){
  NSImage *im=[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
  if (!im) return;
  auto cfg=[NSImageSymbolConfiguration configurationWithPointSize:pt weight:NSFontWeightMedium];
  cfg=[cfg configurationByApplyingConfiguration:[NSImageSymbolConfiguration configurationWithPaletteColors:@[color(c)]]];
  im=[im imageWithSymbolConfiguration:cfg];
  [im drawInRect:{round(x-im.size.width/2),round(y-im.size.height/2),im.size.width,im.size.height}
      fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
}
inline void picture(NSImage *im,R r,float rad=0) {
  if(!im)return;
  auto w=im.size.width,h=im.size.height;
  float k=max(r.size.width/w,r.size.height/h);
  [NSGraphicsContext saveGraphicsState];
  [path(r,rad) addClip];
  [im drawInRect:{NSMidX(r)-k*w/2,NSMidY(r)-k*h/2,k*w,k*h} fromRect:NSZeroRect
       operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
  [NSGraphicsContext restoreGraphicsState];
}
inline void mark(double x,double y,double d) {
  int colors[]={0xff754e,0xffa468,0xffce88,0xffebbd};
  [NSGraphicsContext saveGraphicsState];
  auto tr=[NSAffineTransform transform];
  [tr translateXBy:x yBy:y];[tr rotateByDegrees:24];[tr concat];
  for(int j=0;j<4;j++) {
    double len=(j==0||j==3?.62:1.)*d;
    box({(j-1.5)*d*.23-d*.087,-len/2,d*.174,len},colors[j],d*.087);
  }
  [NSGraphicsContext restoreGraphicsState];
}
inline S stamp(double t){
  int cs=int(round(100*t));return [NSString stringWithFormat:@"%02d:%02d.%02d",cs/6000,cs/100%60,cs%100];
}
inline S profile(int mode){return @[@"O-Log2",@"O-Log",@"Rec.709"][mode];}
inline void warn(S msg){
  auto alert=[NSAlert new];alert.messageText=msg;[alert runModal];
}
struct Hit { R r; int action; };
enum Action {
 Open=1, Save, Input, Undo, Redo, Reset, Play, Prev, Next, LookView, Split, Before,
 Zoom, Move, Seek, Wipe, TabLooks, TabColor, TabFilm, Mood, Film, Ref, Clear,
 Cancel, Reveal, Speaker, Info, CloseInfo, Clip, PrevPage, NextPage, Pan, BW,
 TabTexture, AllLooks, Peek, HideClips, CopyLook, PasteLook, AutoSpot, ToggleLoupe, Haptic, SaveAll, ExportMenu, Projects, NewProject, RenameProject, DeleteProject, ClearMarks, RevealProject, TabRaw,
 ToggleLooks=90, Pick=100, Slide=200, Balance=300, HaloPad, GrainPad, LowNode, HighNode
};
}
