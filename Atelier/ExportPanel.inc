-(void)exportClips:(bool)all {
  [self exportList:!all?@[url]:marked.count?[self markedClips]:clips folder:all];
}
-(void)exportList:(NSArray<NSURL *> *)list folder:(bool)all {
  if(!list.count)return;
  [self stop];[self persist];[self refresh];
  vector<Job> jobs;
  for(NSURL *file in list){
    Job j{file,Edit(),false,1};
    if([file isEqual:url])j.edit=edit;
    else {
      double time=0;
      auto state=[NSUserDefaults.standardUserDefaults dictionaryForKey:entryKey(file)];
      if(!restore(state,j.edit,time)){j.edit.choose(0);j.automatic=true;}
    }
    jobs.push_back(j);
  }
  NSURL *dest;
  if(all){
    auto panel=[NSOpenPanel openPanel];
    panel.canChooseDirectories=YES;panel.canChooseFiles=NO;panel.canCreateDirectories=YES;
    panel.prompt=@"Exportieren";
    panel.directoryURL=[[self projectFolder:project] URLByAppendingPathComponent:@"Exporte" isDirectory:YES];
    panel.message=[NSString stringWithFormat:@"%zu Clips mit ihren jeweiligen Einstellungen exportieren: Videos als HEVC 10 Bit, Fotos als JPEG in voller Auflösung. Gleiche Dateinamen werden nummeriert.",jobs.size()];
    if([panel runModal]!=NSModalResponseOK)return;
    dest=panel.URL;
  }else{
    auto sp=[NSSavePanel savePanel];
    bool still=isPhoto(jobs.front().source);
    sp.allowedContentTypes=still?@[UTTypeJPEG,UTTypeHEIC,UTTypeTIFF]:@[UTTypeQuickTimeMovie];
    sp.allowsOtherFileTypes=NO;
    sp.directoryURL=[[self projectFolder:project] URLByAppendingPathComponent:@"Exporte" isDirectory:YES];
    sp.nameFieldStringValue=[outputName(jobs.front()) stringByAppendingString:still?@".jpg":@".mov"];
    sp.message=still?@"Volle Auflösung · sRGB · mit Aufnahmedaten. Endung .jpg, .heic (10 Bit) oder .tif (16 Bit) wählt das Format."
                    :@"HEVC 10 Bit · Rec.709 · Originalauflösung und Quellzeitpunkte. Bitte einen neuen Namen wählen.";
    if([sp runModal]!=NSModalResponseOK)return;
    dest=sp.URL;
    if([NSFileManager.defaultManager fileExistsAtPath:dest.path]){warn(@"Bitte einen neuen Dateinamen wählen. Bestehende Dateien bleiben erhalten.");return;}
  }
  exporting=true;progress=0;saved=nil;status=nil;self.needsDisplay=YES;
  exportLabel=@"Export vorbereiten";exportFile=isPhoto(jobs.front().source)&&!all?@"Foto   ·   sRGB   ·   Originalgröße":@"HEVC 10 Bit   ·   Rec.709   ·   Originalgröße";exportETA=nil;
  auto cancel=cancelled=make_shared<atomic_bool>(false);
  int count=int(jobs.size());
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{
    auto result=runJobs(jobs,dest,all,*cancel,[&](int i,S filename,double f,double remaining){
      dispatch_async(dispatch_get_main_queue(),^{
        self->exportLabel=all?[NSString stringWithFormat:@"Clip %d von %d",i+1,count]:isPhoto(self->url)?@"Foto entwickeln":@"Video exportieren";
        self->exportFile=filename;
        self->progress=f;
        self->exportETA=remaining<0?nil:[NSString stringWithFormat:@"Noch etwa %d:%02d min",int(remaining)/60,int(remaining)%60];
        self.needsDisplay=YES;
      });
    });
    dispatch_async(dispatch_get_main_queue(),^{
      self->exporting=false;self.needsDisplay=YES;
      if(result.saved)self->saved=dest;
      if(result.errors.count){
        warn([NSString stringWithFormat:@"%d von %d exportiert.\n\n%@",result.saved,count,[result.errors componentsJoinedByString:@"\n"]]);
        return;
      }
      if(cancel->load()&&result.saved<count){
        [self message:[NSString stringWithFormat:@"Abgebrochen   ·   %d von %d gespeichert",result.saved,count]];
      }else [self message:all?[NSString stringWithFormat:@"%d Clips fertig   ·   Im Finder zeigen   ↗",count]:@"Export fertig   ·   Im Finder zeigen   ↗"];
    });
  }});
}
