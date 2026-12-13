-(void)rightMouseDown:(NSEvent *)e {
  auto p=[self convertPoint:e.locationInWindow fromView:nil];
  int a=[self at:p].action,row=a>=3000&&a<4000?a-3000:a>=1000&&a<2000?a-1000:-1;
  if(row>=0 && row<(int)clips.count && !loading && !exporting){
    [NSMenu popUpContextMenu:[self clipMenu:row] withEvent:e forView:self];return;
  }
  if(!image||loading||exporting||!NSPointInRect(p,viewer))return;
  spot={(p.x-displayRect.origin.x)/displayRect.size.width,(p.y-displayRect.origin.y)/displayRect.size.height};
  customSpot=true;loupe=true;
  if(tab!=3)tab=2;
  self.needsDisplay=YES;
}
-(void)scrollWheel:(NSEvent *)e {
  if(exporting || !image)return;
  auto point=[self convertPoint:e.locationInWindow fromView:nil];
  double delta=fabs(e.scrollingDeltaX)>fabs(e.scrollingDeltaY)?e.scrollingDeltaX:e.scrollingDeltaY;
  if(NSPointInRect(point,mediaArea)){
    clipOffset-=delta*(e.hasPreciseScrollingDeltas?1:26);
    focusMedia=false;self.needsDisplay=YES;
  }else if(NSPointInRect(point,lookArea)){
    [railView advance:-delta*(e.hasPreciseScrollingDeltas?1:44)];
  }
}
-(void)feedback:(bool)alignment {
  double now=CACurrentMediaTime();
  if(!alignment && now-lastPulse<.055)return;
  lastPulse=now;
  if(testing){pulseCount++;return;}
  if([NSUserDefaults.standardUserDefaults boolForKey:@"NoHaptics"])return;
  [NSHapticFeedbackManager.defaultPerformer performFeedbackPattern:alignment?NSHapticFeedbackPatternAlignment:NSHapticFeedbackPatternGeneric
      performanceTime:NSHapticFeedbackPerformanceTimeNow];
}
-(void)adjust:(NSPoint)p reset:(bool)reset {
  int i=drag.action;
  if(i==Wipe)split=clamp(float((p.x-viewer.origin.x)/viewer.size.width),.01f,.99f);
  if(i==Pan)pan={startPan.x+p.x-startPoint.x,startPan.y+p.y-startPoint.y};
  if(i==Seek && !rawPhoto){pos=movie->duration*sat((p.x-drag.r.origin.x)/drag.r.size.width);[self refresh];}
  if(i>=Slide && i<=HighNode){
    auto r=drag.r;
    Edit defaults;defaults.choose(edit.look);
    int feedback=0;
    auto set=[&](int k,float u){
      auto q=controls[k];
      float scale=(k==Exposure||k==GrainScale)?100:1;
      float old=edit.v[k],home=defaults.v[k],span=q.high-q.low;
      if(reset){edit.v[k]=home;feedback=2;}
      else {
        float value=q.low+(q.high-q.low)*sat(u);
        if(!precise&&q.low<0&&fabsf(u-.5f)<.012f)value=0;
        if(rotating){
          double delta=(p.x-rotaryLast.x)+(rotaryLast.y-p.y);
          rotaryLast=p;
          rotaryRaw=clamp(rotaryRaw+delta*(precise?.2:1.)/226.,0.,1.);
          value=q.low+span*rotaryRaw;
          if(!precise && fabsf(value-home)<span*.015f)value=home;
        }else if(precise){
          float delta=(k==TintAxis||k==Glow||k==Dust||k==Shadows||k==Highlights)?
            (startPoint.y-p.y)/(r.size.height-10):(p.x-startPoint.x)/(r.size.width-12-(i<Slide+Dials?knobWidth:0));
          value=previous.v[k]+delta*(q.high-q.low)*.2f;
        }
        float next=roundf(scale*clamp(value,q.low,q.high))/scale;
        if(rotating && old!=next && !rotaryMoved){[self remember];rotaryMoved=true;}
        edit.v[k]=next;
        if(old!=next){
          if(next==home||next==q.high||next==q.low||(q.low<0&&next==0))feedback=2;
          else if(!precise && i<Slide+Dials && floor((next-q.low)*10/span)!=floor((old-q.low)*10/span))feedback=max(1,feedback);
        }
      }
    };
    if(i<Slide+Dials){
      set(i-Slide,(p.x-r.origin.x-6-knobWidth)/(r.size.width-12-knobWidth));
    }else if(i==LowNode||i==HighNode){
      int d=i==LowNode?Shadows:Highlights;
      // Invert the displayed curve, including contrast and highlight roll-off.
      float x=i==LowNode?.25f:.75f,lo=0,hi=1;
      float target=sat(1.f-(p.y-r.origin.y)/r.size.height);
      for(int k=0;k<12;k++){
        float mid=(lo+hi)*.5f;
        edit.v[d]=mid*200-100;
        float value=atelierLight::knee(edit.curve(x),edit.v[Shoulder]*.01f);
        if(value<target)lo=mid;else hi=mid;
      }
      set(d,(lo+hi)*.5f);
    }else{
      float u=(p.x-r.origin.x-5)/(r.size.width-10),v=1-(p.y-r.origin.y-5)/(r.size.height-10);
      if(i==Balance){set(Warmth,u);set(TintAxis,v);}
      if(i==HaloPad){set(HaloHue,u);set(Glow,v);}
      if(i==GrainPad){set(GrainScale,u);set(Dust,v);}
    }
    if(feedback)[self feedback:feedback==2];
    if(compare==2)compare=0;
    [self refresh];
  }
  self.needsDisplay=YES;
}
-(void)mouseDown:(NSEvent *)e {
  [self audition:0];
  precise=(e.modifierFlags&NSEventModifierFlagShift)!=0;
  startPoint=[self convertPoint:e.locationInWindow fromView:nil];startPan=pan;
  drag=[self at:startPoint];
  int i=drag.action;
  if((loading||exporting)&&i!=Cancel){drag={};return;}
  if(i>=1000 && i<1000+(int)clips.count && (e.modifierFlags&NSEventModifierFlagShift)){
    [self toggleMarks:@[clips[i-1000]]];
    drag={};return;
  }
  if(i==Peek){peek=true;self.needsDisplay=YES;return;}
  if(i==Seek){[self stop];scrub=true;}
  if(i>=Slide && i<=HighNode) {
    bool dbl=e.clickCount>1 && priorHit==i && e.timestamp-lastClick<=NSEvent.doubleClickInterval+.03;
    rotating=isRotary(drag,startPoint);
    if(rotating && !dbl){
      rotaryLast=startPoint;rotaryMoved=false;
      auto q=controls[i-Slide];
      rotaryRaw=(edit.v[i-Slide]-q.low)/(q.high-q.low);
      previous=edit;lastClick=e.timestamp;priorHit=i;
      [NSCursor.closedHandCursor set];self.needsDisplay=YES;
      return;
    }
    if(!dbl){previous=edit;[self remember];}
    else if(rotating && !rotaryMoved)[self remember];
    else edit=previous;
    priorHit=i;lastClick=e.timestamp;
    [self adjust:startPoint reset:dbl];
    if(dbl){
      // Finish the gesture here. A delayed drag/up must not set the clicked value again.
      drag={};rotating=false;priorHit=0;[self persist];[self refresh];
    }
    return;
  }
  priorHit=0;
  if(i==Seek||i==Wipe||i==Pan)[self adjust:startPoint reset:false];
  else {drag={};[self activate:i];}
}
-(void)mouseDragged:(NSEvent *)e {
  if(rotating)precise=(e.modifierFlags&NSEventModifierFlagShift)!=0;
  if(drag.action)[self adjust:[self convertPoint:e.locationInWindow fromView:nil] reset:false];
}
-(void)mouseUp:(NSEvent *)e {[self endGesture:e];}
-(void)endGesture:(NSEvent *)e {
  bool change=(drag.action>=Slide && drag.action<=HighNode)||scrub;
  if(rotating){
    rotating=false;
    change=rotaryMoved;
    [NSCursor.arrowCursor set];
    if(e)[self mouseMoved:e];
  }
  peek=false;drag={};scrub=false;self.needsDisplay=YES;
  if(change){[self persist];[self refresh];}
}
