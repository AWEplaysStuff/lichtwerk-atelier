-(void)projectPill:(R)pill {
  box(pill,hover==Projects?0x38393d:control,7);
  icon(@"rectangle.stack",pill.origin.x+17,NSMidY(pill),12,sub);
  text(project,{pill.origin.x+31,pill.origin.y,pill.size.width-58,pill.size.height},13,ink,.34);
  icon(@"chevron.up.chevron.down",NSMaxX(pill)-14,NSMidY(pill),9,sub);
  [self hit:Projects rect:pill];
}
-(void)library:(double)w height:(double)h {
  box({0,60,w,h-60},panel);box({w-1,60,1,h-60},border);
  [self projectPill:{12,70,w-58,30}];
  B(nil,@"plus",w-42,70,30,30,Open,1);
  if(marked.count){
    text([NSString stringWithFormat:@"%lu ausgewählt",marked.count],{16,106,w-60,18},11,key,.26);
    icon(@"xmark",w-24,115,10,hover==ClearMarks?ink:sub);
    [self hit:ClearMarks rect:{w-38,103,28,24}];
  }else text([NSString stringWithFormat:clips.count==1?@"%lu Datei":@"%lu Dateien",clips.count],{16,106,w-32,18},11,sub,.2);
  R area={0,130,w,h-135};
  mediaArea=area;
  rowHeight=(w-32)*.51+47;
  double extent=rowHeight*clips.count;
  if(focusMedia){
    double y=[clips indexOfObject:url]*rowHeight;
    clipOffset=min(y,max(clipOffset,y+rowHeight-area.size.height));focusMedia=false;
  }
  clipOffset=clamp(clipOffset,0.,max(0.,extent-area.size.height));
  [NSGraphicsContext saveGraphicsState];NSRectClip(area);
  for(int i=int(clipOffset/rowHeight);i<clips.count;i++){
    double y=area.origin.y+i*rowHeight-clipOffset;
    if(y>=h)break;
    NSURL *file=clips[i];
    S fileID=file.path;
    bool on=[file isEqual:url];
    R r={16,y+3,w-32,rowHeight-47};
    box(r,control,7);
    NSImage *im=posters[fileID];
    if(im)picture(im,r,7);else icon(@"film",NSMidX(r),NSMidY(r),16,sub);
    if(on||hover==1000+i||hover==3000+i)strokeBox(NSInsetRect(r,-2,-2),on?key:sub,8,on?2:1);
    if(durations[fileID]){
      R tag={NSMaxX(r)-51,NSMaxY(r)-24,46,19};
      box(tag,bg,4,.86);
      text([stamp([durations[fileID] doubleValue]) componentsSeparatedByString:@"."].firstObject,tag,11,ink,.25,NSTextAlignmentCenter,true);
    }
    // Selection for export: a ring on hover, a filled check when selected.
    R ring={NSMaxX(r)-29,y+9,21,21};
    if([marked containsObject:fileID]){
      box(NSInsetRect(ring,-1.5,-1.5),bg,12,.55);box(ring,key,10.5);icon(@"checkmark",NSMidX(ring),NSMidY(ring),10,bg);
    }else if(hover==1000+i||hover==3000+i){
      box(ring,bg,10.5,.45);strokeBox(NSInsetRect(ring,.75,.75),hover==3000+i?key:ink,10,1.5);
    }
    text(file.lastPathComponent.stringByDeletingPathExtension,{16,NSMaxY(r)+6,w-32,16},11.5,on?key:ink,.21);
    S info=labels[fileID]?:@"Laden …";
    if(on)info=[NSString stringWithFormat:@"%@   ·   %@",rawPhoto?@"Foto":profile(edit.mode),catalog[edit.look][@"name"]];
    text(info,{16,NSMaxY(r)+22,w-32,16},10.8,sub);
    R hit=NSIntersectionRect({12,y,w-24,rowHeight-4},area);
    [self hit:1000+i rect:hit];
    [self hit:3000+i rect:NSIntersectionRect(NSInsetRect(ring,-4,-4),area)];
  }
  [NSGraphicsContext restoreGraphicsState];
  if(extent>area.size.height)box({w-5,area.origin.y+area.size.height*clipOffset/extent,3,area.size.height*area.size.height/extent},0x494b51,2);
}
-(void)looksAt:(double)x width:(double)w height:(double)h {
  box({x,h-159,w,159},panel);box({x,h-159,w,1},border);
  text(@"Looks",{x+16,h-149,68,26},15,ink,.34);
  B(@"Alle",nil,x+81,h-149,47,26,AllLooks,group==0?3:0);
  B(@"Stimmungen",nil,x+131,h-149,106,26,Mood,group==1?3:0);
  B(@"Filmprofile",nil,x+240,h-149,89,26,Film,group==2?3:0);
  int start=group==2?8:0,n=group==0?18:group==1?8:10;
  lookArea={x,h-159,w,159};
  railView.hidden=exporting;
  R bounds={x,h-115,w,115};
  if(!NSEqualRects(railView.frame,bounds))railView.frame=bounds;
  if(shelf.first!=start||shelf.count!=n){
    shelf.first=start;shelf.count=n;
    shelf.frame={0,0,2*inset+pitch*n-12,107};
    shelf.needsDisplay=YES;
  }
  if(resetRail){[railView advance:-100000];resetRail=false;}
  if(focusTile){[shelf reveal:edit.look];focusTile=false;}
  if(drawnLook!=edit.look||drawnTick!=token){
    drawnLook=edit.look;drawnTick=token;shelf.needsDisplay=YES;
  }
  double offset=clamp(railView.contentView.bounds.origin.x,0.,max(0.,shelf.frame.size.width-w));
  arrowFlags=(offset>1?1:0)|(offset+w<shelf.frame.size.width-1?2:0);
  visibleStart=max(0,int(floor((offset+2)/pitch)));
  visibleEnd=min(n,int(ceil((offset+w-2*inset)/pitch)));
  text([NSString stringWithFormat:@"%d – %d / %d",visibleStart+1,visibleEnd,n],
       {x+w-158,h-149,78,26},11,sub,.23,NSTextAlignmentRight,true);
  B(nil,@"chevron.left",x+w-69,h-150,26,28,PrevPage,offset>1?1:4);
  B(nil,@"chevron.right",x+w-39,h-150,26,28,NextPage,offset+w<shelf.frame.size.width-1?1:4);
}
-(void)railChanged:(NSNotification *)note {
  if(shelf.highlight>=0){shelf.highlight=-1;shelf.needsDisplay=YES;}
  if(railView.hidden)return;
  double x=railView.contentView.bounds.origin.x,w=railView.contentSize.width;
  int flags=(x>1?1:0)|(x+w<shelf.frame.size.width-1?2:0);
  if(flags==arrowFlags && max(0,int(floor((x+2)/pitch)))==visibleStart &&
     min(shelf.count,int(ceil((x+w-2*inset)/pitch)))==visibleEnd)return;
  [self setNeedsDisplayInRect:{NSMaxX(lookArea)-160,NSMinY(lookArea),160,42}];
}
