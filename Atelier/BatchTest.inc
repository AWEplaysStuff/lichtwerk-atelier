static int testBatch(NSArray<NSString *> *args){
  if((args.count!=4 && args.count!=5) || !loadCatalog())return 1;
  NSURL *file=[NSURL fileURLWithPath:args[2]],*folder=[NSURL fileURLWithPath:args[3] isDirectory:YES];
  Job j{file,Edit(),true,1};j.edit.choose(0);j.hdrOutput=[args containsObject:@"--hdr"];
  Job b=j;b.edit.choose(1);b.edit.v[Crisp]=-35;
  atomic_bool cancel=false;
  double last=0;
  auto result=runJobs({j,b,j},folder,true,cancel,[&](int i,S filename,double fraction,double eta){
    assert(fraction>=last && fraction<=1);
    last=fraction;
    if(fraction==1)NSLog(@"Fertig %@",filename);
  });
  NSLog(@"%d Exporte, Fehler %@",result.saved,result.errors);
  if(result.saved!=3 || last!=1)return 2;
  auto next=freshPath(folder,outputName(j),j.hdrOutput?@"mp4":@"mov");
  auto stopped=runJobs({j,b},folder,true,cancel,[&](int,S,double,double){cancel=true;});
  if(stopped.saved || !cancel.load() || [NSFileManager.defaultManager fileExistsAtPath:next.path])return 3;
  NSLog(@"Abbruch OK");
  return 0;
}
