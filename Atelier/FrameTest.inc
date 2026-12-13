static int frameTest(NSArray<NSString *> *args){
  if(args.count<6 || !loadCatalog())return 1;
  LW::Movie m;
  if(!m.open([NSURL fileURLWithPath:args[2]]))return 2;
  auto p=m.read([args[3] doubleValue]);
  if(!p)return 3;
  Edit edit;
  auto id=[[catalog valueForKey:@"name"] indexOfObject:args[5]];
  if(id>=catalog.count)return 4;
  edit.choose((int)id);
  int dim=1600;
  for(NSUInteger i=6;i<args.count;i++){
    auto pair=[args[i] componentsSeparatedByString:@"="];
    if(pair.count!=2)return 5;
    S key=pair[0];float v=[pair[1] floatValue];
    if([key isEqual:@"mode"])edit.mode=v;
    else if([key isEqual:@"dim"])dim=v;
    else{
      NSArray *names=@[@"amount",@"exposure",@"contrast",@"warm",@"sat",@"skin",@"depth",@"glow",@"grain",@"vignette",@"reference",@"shadows",@"highlights",@"tint",@"shoulder",@"shine",@"glowHue",@"glowSize",@"cut",@"grainSize",@"grainColor",@"sharp",@"spread"];
      auto d=[names indexOfObject:key];if(d>=Dials)return 6;
      edit.v[d]=v;
    }
  }
  auto sm=LW::reduce(*p,dim);
  auto f=edit.render(sm);
  auto img=LW::display(f,sm.w,sm.h);
  auto rep=[[NSBitmapImageRep alloc] initWithCGImage:[img CGImageForProposedRect:nil context:nil hints:nil]];
  return [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:args[4] atomically:YES]?0:7;
}
