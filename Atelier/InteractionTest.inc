-(void)testControls {
  Edit old;old.choose(1);
  old.v[Glow]=44;old.v[Dust]=12;old.v[Edges]=20;old.v[Depth]=38;old.v[Skin]=55;
  old.v[GrainScale]=1;old.v[HaloCut]=70;old.v[Scatter]=62;
  NSMutableDictionary *stored=[serialize(old,2.4) mutableCopy];
  Edit restored;double time=0;
  assert(restore(stored,restored,time)&&restored.v[Glow]==44);
  [stored removeObjectForKey:@"engine"];
  assert(restore(stored,restored,time)&&restored.v[Glow]==55&&restored.v[Dust]==15&&restored.v[Edges]==25);
  assert(restored.v[Depth]==0&&restored.v[Skin]==80&&restored.v[GrainScale]==1.5&&restored.v[HaloCut]==71);
  assert(time==2.4&&restored.v[Scatter]==62);
  auto a=v;
  auto shelf=a->shelf;
  auto rail=a->railView;
  double pitch=shelf.pitch;
  auto offset=[&]{return rail.contentView.bounds.origin.x;};
  auto checkScroll=[&](int horizontal){
    auto event=CGEventCreateScrollWheelEvent(nullptr,kCGScrollEventUnitPixel,2,0,horizontal);
    CGEventSetIntegerValueField(event,kCGScrollWheelEventIsContinuous,1);
    auto e=[NSEvent eventWithCGEvent:event];
    assert(e.hasPreciseScrollingDeltas);
    NSLog(@"Event dx %.3f dy %.3f offset %.3f limit %.3f",e.scrollingDeltaX,e.scrollingDeltaY,offset(),shelf.frame.size.width-rail.contentSize.width);
    [rail scrollWheel:e];
    CFRelease(event);
  };
  auto before=a->image;
  [rail advance:300];
  checkScroll(-19);
  double first=offset()-300;
  NSLog(@"Scroll %.2f",first);
  assert(first>0 && first<pitch);
  checkScroll(-24);
  assert(offset()-300>first && offset()-300<pitch && a->image==before && a->edit.look==0);
  [rail advance:80000];
  double end=offset();
  assert(abs(end+rail.contentSize.width-shelf.frame.size.width)<1);
  NSPoint p=[shelf convertPoint:{NSMidX([shelf card:17]),30} toView:nil];
  auto event=[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:p modifierFlags:0 timestamp:.2 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1];
  [shelf mouseDown:event];assert(a->edit.look==17);
  [a activate:Undo];assert(a->edit.look==0);
  [rail advance:-80000];assert(abs(offset())<1);
  for(auto target:a->hits){
    if(target.action!=Slide+Strength)continue;
    auto knob=[a convertPoint:{NSMinX(target.r)+25,NSMidY(target.r)} toView:nil];
    auto e=[&](NSEventType type,int count,int dy,bool fine=false){
      return [NSEvent mouseEventWithType:type location:{knob.x,knob.y+dy} modifierFlags:fine?NSEventModifierFlagShift:0
                                    timestamp:count*.04 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:count pressure:1];
    };
    float start=a->edit.v[Strength];
    [a mouseDown:e(NSEventTypeLeftMouseDown,1,0)];
    assert(a->rotating && a->edit.v[Strength]==start);
    [a mouseDragged:e(NSEventTypeLeftMouseDragged,1,45)];
    assert(a->edit.v[Strength]==70);
    [a mouseDragged:e(NSEventTypeLeftMouseDragged,1,90,true)];
    assert(a->edit.v[Strength]==74);
    [a mouseUp:e(NSEventTypeLeftMouseUp,1,90)];
    [a mouseDown:e(NSEventTypeLeftMouseDown,1,0)];
    [a mouseUp:e(NSEventTypeLeftMouseUp,1,0)];
    [a mouseDown:e(NSEventTypeLeftMouseDown,2,0)];
    [a mouseDragged:e(NSEventTypeLeftMouseDragged,2,30)];
    [a mouseUp:e(NSEventTypeLeftMouseUp,2,30)];
    assert(a->edit.v[Strength]==start && a->pulseCount>0);
    [a activate:Undo];assert(a->edit.v[Strength]==74);
    [a activate:Undo];assert(a->edit.v[Strength]==start);
    a->hover=0;a->rotaryHover=false;a->future.clear();
    NSLog(@"Scrollen, letzter Look, Drehregler, Feineinstellung, Zurücksetzen und Undo OK");
    return;
  }
  assert(false);
}
