-(void)slider:(int)d x:(double)x y:(double)y width:(double)w {
  auto q=controls[d];
  float val=edit.v[d];
  bool hot=hover==Slide+d||drag.action==Slide+d;
  double u=(val-q.low)/(q.high-q.low);
  float home=q.initial;
  if(d==Edges)home=roundf([catalog[edit.look][@"vignette"] floatValue]*100);
  rotary(d,x+19,y+19,u,(home-q.low)/(q.high-q.low),hot,rotating&&drag.action==Slide+d);
  double left=x+knobWidth,room=w-knobWidth;
  text(q.name,{left,y,room-74,18},12.8,hot?ink:0xe6e5e3,.17);
  text(valueText(d,val),{x+w-90,y,90,18},12.7,hot||d==Strength?key:ink,.31,NSTextAlignmentRight,true);
  R r={left,y+18,room,21};
  track(d,r,u,hot);
  [self hit:Slide+d rect:{x-6,y-2,w+12,42}];
}
-(void)inspector:(double)x width:(double)w height:(double)h {
  box({x,60,w,h-60},panel);
  box({x,60,1,h-60},border);
  x+=21;w-=42;
  NSDictionary *current=catalog[edit.look];
  text(current[@"name"],{x,74,w-44,29},21,ink,.38);
  B(nil,@"arrow.counterclockwise",x+w-32,73,32,31,Reset,0);
  text(current[@"desc"],{x,104,w,18},12,sub);
  [self slider:Strength x:x y:137 width:w];
  box({x,196,w,37},bg,9);
  // Photos get the RAW development as an extra first tab.
  int tabs=rawPhoto?5:4,first=rawPhoto?1:0;
  if(rawPhoto)B(@"RAW",nil,x+3,199,w/5-6,31,TabRaw,tab==4?1:0);
  for(int i=0;i<4;i++){
    S name=@[@"Licht",@"Farbe",@"Schein",@"Textur"][i];
    double tw=w/tabs;
    int action[]={TabLooks,TabColor,TabFilm,TabTexture};
    B(name,nil,x+3+(i+first)*tw,199,tw-6,31,action[i],tab==i?1:0);
  }
  double top=252,bottom=h-70,space=bottom-top;
  auto label=[&](S a,S b,double y) {
    text(a,{x,y,w*.38,20},13,ink,.28);
    text(b,{x+w*.375,y,w*.625,20},12,key,.31,NSTextAlignmentRight,true);
  };
  auto slider=[&](int i,double y){[self slider:i x:x y:y width:w];};
  auto pad=[&](int id,double y,double height) {
    R r={x,y,w,height};
    auto center=customSpot?spot:id==HaloPad?lightSpot:NSPoint{.5,.5};
    drawPad(r,id,edit,loupe?image->after:nil,center,source->w,source->h);[self hit:id rect:NSInsetRect(r,-5,-5)];
  };
  auto detailSwitch=[&](double yy, S caption) {
    B(@"Lupe",@"magnifyingglass",x+w-74,yy,74,23,ToggleLoupe,loupe?3:1);
    if(loupe && customSpot)B(@"Zurück zum Feld",nil,x,yy,125,23,AutoSpot,1);
    else text(loupe?@"Rechtsklick ins Bild zum Wählen":caption,{x,yy,w-78,23},11.4,sub);
  };
  if(tab==4 && rawPhoto){
    bool raw=rawPhoto->raw!=nil;
    label(raw?@"RAW-Entwicklung":@"Grundeinstellung",raw?rawPhoto->camera:@"",top);
    vector<int> dials=raw?vector<int>{RawTemp,RawTint,RawExposure,RawTone,RawNoise,RawChroma,RawSharp}
                         :vector<int>{RawTemp,RawTint,RawExposure,RawTone};
    double sy=top+34,gap=min(66.,(bottom-sy-4)/dials.size());
    for(size_t k=0;k<dials.size();k++)slider(dials[k],sy+k*gap);
  } else if(tab==0){
    double chartH=clamp(space*.31,100.,192.);
    double gap=min(69.,(space-chartH-83)/4);
    label(@"Tonkurve",@"Punkte ziehen",top);
    R r={x,top+30,w,chartH};
    graph(r,edit,*image);
    for(int j=0;j<2;j++){
      R half={x+w*.5*j,top+30,w*.5,chartH};
      [self hit:j?HighNode:LowNode rect:half];
      int k=j?Highlights:Shadows;
      auto title=[NSString stringWithFormat:@"%@  %@",controls[k].name,valueText(k,edit.v[k])];
      text(title,{half.origin.x,NSMaxY(r)+5,w*.5,20},11.5,edit.v[k]?key:sub,.19,j?NSTextAlignmentRight:NSTextAlignmentLeft,true);
    }
    double sy=NSMaxY(r)+43;
    slider(Exposure,sy);slider(Contrast,sy+gap);
    slider(Shoulder,sy+gap*2);
    slider(Depth,sy+gap*3);
  } else if(tab==1){
    double ph=clamp(space*.31,98.,188.);
    label(@"Weißabgleich",@"Ziehen zum Mischen",top);
    pad(Balance,top+32,ph);
    double sy=top+ph+43;
    text(valueText(Warmth,edit.v[Warmth]),{x,sy,w*.48,19},12,sub,.2);
    text(valueText(TintAxis,edit.v[TintAxis]),{x+w*.5,sy,w*.5,19},12,sub,.2,NSTextAlignmentRight);
    sy+=32;
    double gap=min(67.,(bottom-sy-98)/2);
    slider(Density,sy);slider(Skin,sy+gap);
    sy+=2*gap+4;
    B(edit.fit.active?@"Foto wechseln":@"Referenzfoto laden",@"photo",x,sy,w-(edit.fit.active?41:0),32,Ref,1);
    if(edit.fit.active){
      B(nil,@"xmark",x+w-33,sy,33,32,Clear,1);
      slider(Reference,sy+42);
      if(sy+110<bottom)text(edit.photoName,{x,sy+87,w,20},11.5,sub);
    }else text(@"Übernimmt Licht und Farbstimmung.",{x,sy+40,w,22},12,sub);
  } else if(tab==2){
    double ph=clamp(space*.255,87.,163.);
    label(@"Halation",[NSString stringWithFormat:@"%@  ·  %.0f %%",valueText(HaloHue,edit.v[HaloHue]),edit.v[Glow]],top);
    pad(HaloPad,top+32,ph);
    double sy=top+ph+65,gap=min(64.,(space-ph-119)/4);
    detailSwitch(sy-28,@"Farbe quer · Stärke nach oben");
    slider(HaloRadius,sy);slider(HaloCut,sy+gap);
    double dy=sy+gap*2;
    box({x,dy,w,1},border);
    text(@"Lichtschein um helle Flächen",{x,dy+8,w,21},12,sub,.18);
    slider(Scatter,dy+37);slider(ScatterRadius,dy+37+gap);
  } else {
    double ph=clamp(space*.30,106.,172.);
    label(@"Filmkorn",[NSString stringWithFormat:@"%.2f px  ·  %.0f %%",edit.v[GrainScale],edit.v[Dust]],top);
    pad(GrainPad,top+32,ph);
    double sy=top+ph+44;
    detailSwitch(sy-3,@"Größe quer · Menge nach oben");
    double gap=min(68.,(bottom-sy-31)/3);
    slider(GrainColor,sy+31);slider(Crisp,sy+31+gap);slider(Edges,sy+31+2*gap);
  }
  box({x,h-66,w,1},border);
  int focus=drag.action?drag.action:hover;
  if(S help=hint(focus)){
    if(rotating||(rotaryHover&&!drag.action)){
      text(@"Hoch oder rechts ziehen für mehr",{x,h-56,w,20},12,ink,.18);
      text(@"⇧ fein   ·   ⌥ Vergleich   ·   Doppelklick zurück",{x,h-34,w,18},11.5,sub,.12);
      return;
    }
    auto k=parameter(focus);
    if(k==ScatterRadius && !edit.v[Scatter])help=@"Zuerst den Lichtschein aufdrehen.";
    if((k==HaloRadius||k==HaloCut)&&!edit.v[Glow])help=@"Zuerst im Feld die Halation hochziehen.";
    if(k==GrainColor && !edit.v[Dust])help=@"Zuerst im Feld das Korn hochziehen.";
    text(help,{x,h-56,w,20},12,ink,.18);
    text(bypass?@"⌥ loslassen, um den Effekt zu sehen":compare==2?@"Zum Vergleichen auf Look wechseln":@"⌥ halten für Vergleich   ·   Doppelklick zurück",{x,h-34,w,18},11.5,bypass?key:sub,.12);
    return;
  }
  auto &im=*image;
  S tone=im.bias>1?@"Kaum neutrale Flächen":im.bias>.025?@"Warmes Licht":im.bias<-.025?@"Kühles Licht":@"Ausgewogenes Licht";
  text(tone,{x,h-56,w-32,21},12,ink,.28);
  text([NSString stringWithFormat:@"Fast schwarz %.1f %%    ·    Weißlimit %.1f %%",im.dark,im.bright],{x,h-35,w,19},11.5,sub,.1,NSTextAlignmentLeft,true);
  icon(@"waveform.path.ecg",x+w-15,h-37,16,sub);
}
