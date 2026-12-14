// Measure the UI export function, excluding UI setup and the file picker.
static int bench(NSArray<NSString*> *args){
  if(args.count<6 || !loadCatalog())return 2;
  auto file=[NSURL fileURLWithPath:args[2]];
  auto idx=[[catalog valueForKey:@"name"] indexOfObject:args[4]];
  if(idx>=catalog.count)return 3;
  Job j{file,Edit(),true,1};j.edit.choose(int(idx));
  if(args.count>6 && ![args[6] isEqual:@"--hdr"])j.edit.v[Depth]=[args[6] floatValue];  // optional Lokaler Kontrast
  if([args containsObject:@"--neutral"])j.edit=plain(2);
  j.hdrOutput=[args containsObject:@"--camera"]?3:[args containsObject:@"--mobile"]?2:[args containsObject:@"--hdr"];
  j.share=[args containsObject:@"--chat"];
  atomic_bool stop=false;
  for(int n=1;n<=[args[5] intValue];n++)@autoreleasepool{
    S path=[NSString stringWithFormat:@"%@-%d.%@",args[3],n,isPhoto(file)?@"jpg":(j.hdrOutput||j.share)?@"mp4":@"mov"];
    double t=CACurrentMediaTime();
    auto result=runJobs({j},[NSURL fileURLWithPath:path],false,stop,[](int,S,double,double){});
    double elapsed=CACurrentMediaTime()-t;
    if(!result.saved){NSLog(@"Fehler %@",result.errors);return 1;}
    printf("%s\t%s\t%.6f\n",path.UTF8String,args[4].UTF8String,elapsed);fflush(stdout);
  }
  return 0;
}
