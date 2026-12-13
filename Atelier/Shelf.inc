// The clip view owns the scrolling offset and momentum. Keep the inspector and
// viewer outside its layer tree, so scrolling never requests a video render.
static constexpr double pitch=150, inset=16;
@interface LookRail : NSScrollView { int axis; }
-(void)advance:(double)dx;
@end
@implementation LookRail
-(void)advance:(double)dx {
  auto v=self.contentView;
  double right=max(0.,self.documentView.frame.size.width-v.bounds.size.width);
  [v scrollToPoint:{clamp(v.bounds.origin.x+dx,0.,right),0}];
  [self reflectScrolledClipView:v];
}
-(void)scrollWheel:(NSEvent *)e {
  bool gesture=e.phase!=NSEventPhaseNone||e.momentumPhase!=NSEventPhaseNone;
  if(e.hasPreciseScrollingDeltas && gesture){
    // Keep the dominant axis for the entire gesture, including momentum.
    if(e.phase==NSEventPhaseBegan||e.phase==NSEventPhaseMayBegin)axis=0;
    if(!axis && (e.scrollingDeltaX||e.scrollingDeltaY))
      axis=fabs(e.scrollingDeltaY)>fabs(e.scrollingDeltaX)?2:1;
    // Consume every device delta exactly once. AppKit supplies the
    // deceleration as separate momentum events after the fingers lift.
    [self advance:axis==2?-e.scrollingDeltaY:-e.scrollingDeltaX];
    if(e.phase==NSEventPhaseBegan)[self flashScrollers];
    return;
  }
  // Pixel events without gesture phases (including third-party drivers)
  // and traditional wheel steps should move immediately.
  double d=fabs(e.scrollingDeltaX)>fabs(e.scrollingDeltaY)?e.scrollingDeltaX:e.scrollingDeltaY;
  [self advance:-d*(e.hasPreciseScrollingDeltas?1:44)];
}
@end

@interface LookStrip : NSView
@property(nonatomic,weak) AtelierView *owner;
@property(nonatomic) int first,count,highlight;
-(void)reveal:(int)idx;
@end
@implementation LookStrip
-(BOOL)isFlipped{return YES;}
-(R)card:(int)idx {
  return {inset+pitch*(idx-_first),6,pitch-12,74};
}
-(int)indexAt:(NSPoint)pt {
  if(pt.x<inset||pt.y<3||pt.y>106)return -1;
  int i=int((pt.x-inset)/pitch)+_first;
  if(i>=_first+_count||pt.x>NSMaxX([self card:i]))return -1;
  return i;
}
-(void)reveal:(int)i {
  if(i<_first || i>=_first+_count)return;
  R r=[self card:i];
  [self scrollRectToVisible:NSInsetRect(r,-inset,0)];
}
-(void)mouseDown:(NSEvent *)e {
  auto root=self.owner;
  int i=[self indexAt:[self convertPoint:e.locationInWindow fromView:nil]];
  if(!root || root->loading || root->exporting || i<0)return;
  [self.window makeFirstResponder:root];
  if(root->edit.look!=i)[root activate:Pick+i];
  [self reveal:i];
}
-(void)drawRect:(R)dirty {
  auto root=self.owner;
  if(!root)return;
  box(dirty,panel);
  for(int i=_first;i<_first+_count;i++){
    R r=[self card:i];
    if(!NSIntersectsRect(dirty,NSInsetRect(r,-4,-30)))continue;
    box(r,control,7);picture(root->tiles[i],r,7);
    bool active=root->edit.look==i;
    if(active||_highlight==i)strokeBox(NSInsetRect(r,-2,-2),active?key:sub,9,active?2:1);
    if(active){
      box({r.origin.x+7,r.origin.y+7,19,19},key,10);
      icon(@"checkmark",r.origin.x+16.5,r.origin.y+16.5,10,bg);
    }
    text(catalog[i][@"name"],{r.origin.x,84,r.size.width,20},12.4,active?key:ink,active?.35:.18);
  }
}
@end
