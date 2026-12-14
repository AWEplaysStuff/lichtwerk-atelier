-(void)persist {
  if(!url || !source || !recordID || testing)return;
  NSDictionary *state=serialize(edit,pos);
  [NSUserDefaults.standardUserDefaults setObject:state forKey:recordID];
  labels[url.path]=[NSString stringWithFormat:@"%@   ·   %@",rawPhoto?@"Foto":profile(edit.mode),catalog[edit.look][@"name"]];
  [self saveProject];
}
-(void)selectClip:(NSURL *)file {
  if(exporting || !file)return;
  [self stop];[self persist];
  int ticket=++token;
  loading=true;bypass=0;pending=false;self.needsDisplay=YES;
  bool grey=mono;
  NSString *identity=entryKey(file);
  NSDictionary *state=testing?nil:[NSUserDefaults.standardUserDefaults dictionaryForKey:identity];
  dispatch_async(work,^{@autoreleasepool{
    auto m=make_shared<LW::Movie>();
    Edit next;next.choose(0);double time=0;
    auto photo=isPhoto(file)?Photo::open(file):nullptr;
    bool opened=photo||m->open(file);
    bool restored=opened && restore(state,next,time);
    if(photo){next.mode=2;time=0;}
    else if(opened && (!restored||m->hdrTransfer))next.mode=detect(*m);
    auto p=photo?photo->develop(next,PhotoSide):opened?m->read(time):nullptr;
    auto first=make_shared<atelier::Image>();
    if(p)first->make(*p,next,grey,nullptr,photo?PreviewMode::Photo:m->hdrTransfer?PreviewMode::HDR:PreviewMode::Camera);
    dispatch_async(dispatch_get_main_queue(),^{
      if(ticket!=self->token)return;
      self->loading=false;self.needsDisplay=YES;
      if(!p){
        self->labels[file.path]=@"Nicht lesbar";
        warn(photo||isPhoto(file)?@"Dieses Foto lässt sich nicht öffnen.":@"Dieser Clip lässt sich nicht dekodieren. Bitte ein anderes Video wählen.");return;
      }
      self->recordID=identity;self->url=file;self->movie=m;self->pos=min(time,m->duration);
      self->rawPhoto=photo;shotKelvin=photo&&photo->raw?photo->kelvin:0;
      if(photo)self->tab=photo->raw?4:0;else if(self->tab==4)self->tab=0;
      self->source=p;self->lightSpot=brightEdge(*p,next.mode);self->customSpot=false;self->zoom=false;self->pan=NSZeroPoint;
      self->status=nil;self->saved=nil;self->history.clear();self->future.clear();
      self->edit=next;self->focusMedia=true;[self focusLook];
      self->audio=nil;
      AVAssetTrack *track=[m->asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
      if(track){
        auto mix=[AVMutableComposition composition];
        auto sound=[mix addMutableTrackWithMediaType:AVMediaTypeAudio preferredTrackID:kCMPersistentTrackID_Invalid];
        if([sound insertTimeRange:track.timeRange ofTrack:track atTime:track.timeRange.start error:nil]){
          self->audio=[AVPlayer playerWithPlayerItem:[AVPlayerItem playerItemWithAsset:mix]];
          self->audio.muted=self->mute;
        }
      }
      for(auto &im:self->strip) im=nil;
      for(auto &im:self->tiles) im=nil;
      self->image=first;
      [self thumbnails];
      if(!photo)[self timeline];
    });
    if(p&&!photo)if(auto dev=MTLCreateSystemDefaultDevice())Develop::pipelines(dev);
  }});
}
-(void)files:(NSArray<NSURL *> *)files {
  if(exporting || !files.count)return;
  [self stop];
  // A project file or project folder opens that project. One from elsewhere is copied in first.
  for(NSURL *u in files){
    NSNumber *dir=nil;[u getResourceValue:&dir forKey:NSURLIsDirectoryKey error:nil];
    NSURL *folder=[u.pathExtension isEqual:@"lichtwerk"]?u.URLByDeletingLastPathComponent:dir.boolValue?u:nil;
    S name=folder.lastPathComponent;
    if(!folder || ![NSFileManager.defaultManager fileExistsAtPath:[folder URLByAppendingPathComponent:[name stringByAppendingPathExtension:@"lichtwerk"]].path])continue;
    if(![folder.URLByStandardizingPath isEqual:[self projectFolder:name].URLByStandardizingPath]){
      if([[self projectNames] containsObject:name]){warn([NSString stringWithFormat:@"Ein Projekt „%@“ gibt es schon in Lichtwerk.",name]);return;}
      NSError *error;
      if(![NSFileManager.defaultManager copyItemAtURL:folder toURL:[self projectFolder:name] error:&error]){warn(error.localizedDescription);return;}
    }
    [self openProject:name];return;
  }
  NSMutableOrderedSet *imports=[NSMutableOrderedSet orderedSet];
  for(NSURL *u in expandFiles(files))  // links from a project's Clips folder count as the original
    [imports addObject:[NSFileManager.defaultManager destinationOfSymbolicLinkAtPath:u.path error:nil]?u.URLByResolvingSymlinksInPath:u];
  if(!imports.count){warn(@"Keine Videos (MP4, MOV, M4V) oder Fotos (DNG und andere RAW, JPEG, HEIC, TIFF) gefunden.");return;}
  auto list=[NSMutableOrderedSet orderedSetWithArray:clips?:@[]];
  [list unionOrderedSet:imports];clips=list.array;
  [self saveProject];
  [self selectClip:imports.firstObject];
  for(NSURL *u in imports){
    if(posters[u.path])continue;
    bool test=testing;
    dispatch_async(mediaJobs,^{@autoreleasepool{
      LW::Movie m;
      Edit options;double time=0;
      auto state=test?nil:[NSUserDefaults.standardUserDefaults dictionaryForKey:entryKey(u)];
      bool edited=restore(state,options,time);
      auto photo=isPhoto(u)?Photo::open(u):nullptr;
      bool ok=photo||m.open(u);
      auto p=photo?photo->develop(options,336):ok?m.read(min(1.,m.duration*.3)):nullptr;
      if(!p){dispatch_async(dispatch_get_main_queue(),^{self->labels[u.path]=@"Nicht lesbar";});return;}
      if(photo)options.mode=2;
      else if(!edited||m.hdrTransfer)options.mode=detect(m);
      auto tiny=LW::reduce(*p,336);
      auto im=LW::display(tiny.neutral(options.mode),tiny.w,tiny.h);
      NSNumber *duration=photo?nil:@(m.duration);
      S kind=photo?@"Foto":profile(options.mode);
      S desc=edited?[NSString stringWithFormat:@"%@   ·   %@",kind,catalog[options.look][@"name"]]:kind;
      dispatch_async(dispatch_get_main_queue(),^{
        self->posters[u.path]=im;if(duration)self->durations[u.path]=duration;
        if(!self->labels[u.path])self->labels[u.path]=desc;
        self.needsDisplay=YES;
      });
    }});
  }
}
// Each project is a folder in ~/Filme/Lichtwerk:
//   <Name>/<Name>.lichtwerk  JSON with clip paths, export selection and a copy of each clip's settings
//   <Name>/Clips/            symlinks to the original videos, so the project reads well in the Finder
//   <Name>/Exporte/          default destination for exports
-(NSURL *)projectsRoot {
  static NSURL *root;
  if(!root){
    root=testing?[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"Lichtwerk-Test-%d",getpid()]] isDirectory:YES]
                :[[NSFileManager.defaultManager URLsForDirectory:NSMoviesDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"Lichtwerk" isDirectory:YES];
    [NSFileManager.defaultManager createDirectoryAtURL:root withIntermediateDirectories:YES attributes:nil error:nil];
  }
  return root;
}
-(NSURL *)projectFolder:(S)name {return [[self projectsRoot] URLByAppendingPathComponent:name isDirectory:YES];}
-(NSURL *)projectFile:(S)name {return [[self projectFolder:name] URLByAppendingPathComponent:[name stringByAppendingPathExtension:@"lichtwerk"]];}
-(NSArray<S> *)projectNames {
  NSMutableArray *names=[NSMutableArray array];
  for(S n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:[self projectsRoot].path error:nil])
    if([NSFileManager.defaultManager fileExistsAtPath:[self projectFile:n].path])[names addObject:n];
  return [names sortedArrayUsingSelector:@selector(localizedStandardCompare:)];
}
-(NSDictionary *)readProject:(S)name {
  NSData *data=[NSData dataWithContentsOfURL:[self projectFile:name]];
  id d=data?[NSJSONSerialization JSONObjectWithData:data options:0 error:nil]:nil;
  return [d isKindOfClass:NSDictionary.class]?d:nil;
}
-(NSArray<S> *)paths:(NSDictionary *)doc {
  NSMutableArray *paths=[NSMutableArray array];
  for(NSDictionary *c in [doc[@"clips"] isKindOfClass:NSArray.class]?doc[@"clips"]:@[])
    if([c isKindOfClass:NSDictionary.class] && [c[@"path"] isKindOfClass:NSString.class])[paths addObject:c[@"path"]];
  return paths;
}
-(bool)writeProject:(S)name clips:(NSArray<NSURL *> *)list selected:(NSArray<S> *)selected {
  if(!name.length || ![name isEqual:name.lastPathComponent] || [name isEqual:@"."] || [name isEqual:@".."])return false;
  auto fm=NSFileManager.defaultManager;
  NSURL *folder=[self projectFolder:name];
  if([fm destinationOfSymbolicLinkAtPath:folder.path error:nil])return false;
  for(S sub in @[@"Clips",@"Exporte"]){
    NSURL *dir=[folder URLByAppendingPathComponent:sub isDirectory:YES];
    if([fm destinationOfSymbolicLinkAtPath:dir.path error:nil] ||
       ![fm createDirectoryAtURL:dir withIntermediateDirectories:YES attributes:nil error:nil])return false;
  }
  NSMutableArray *items=[NSMutableArray array];
  for(NSURL *u in list){
    NSDictionary *state=testing?nil:[NSUserDefaults.standardUserDefaults dictionaryForKey:entryKey(u)];
    [items addObject:state?@{@"path":u.path,@"edit":state}:@{@"path":u.path}];
  }
  NSDictionary *doc=@{@"format":@1,@"name":name,@"clips":items,
                      @"selected":[selected?:@[] sortedArrayUsingSelector:@selector(localizedStandardCompare:)]};
  NSData *data=[NSJSONSerialization dataWithJSONObject:doc options:NSJSONWritingPrettyPrinted|NSJSONWritingSortedKeys error:nil];
  if(![data writeToURL:[self projectFile:name] atomically:YES])return false;
  // Keep Clips/ in step with the list: drop stale links, add missing ones. Real files there are never touched.
  NSURL *dir=[folder URLByAppendingPathComponent:@"Clips" isDirectory:YES];
  NSMutableSet *linked=[NSMutableSet set],*wanted=[NSMutableSet setWithArray:[list valueForKey:@"path"]];
  for(S n in [fm contentsOfDirectoryAtPath:dir.path error:nil]){
    S link=[dir.path stringByAppendingPathComponent:n];
    S target=[fm destinationOfSymbolicLinkAtPath:link error:nil];
    if(!target)continue;
    if([wanted containsObject:target]&&![linked containsObject:target])[linked addObject:target];
    else [fm removeItemAtPath:link error:nil];
  }
  for(NSURL *u in list){
    if([linked containsObject:u.path])continue;
    S stem=u.lastPathComponent.stringByDeletingPathExtension,ext=u.pathExtension;
    for(int n=1;;n++){
      S file=n==1?u.lastPathComponent:[[NSString stringWithFormat:@"%@ (%d)",stem,n] stringByAppendingPathExtension:ext];
      S link=[dir.path stringByAppendingPathComponent:file];
      if([fm fileExistsAtPath:link]||[fm destinationOfSymbolicLinkAtPath:link error:nil])continue;
      [fm createSymbolicLinkAtPath:link withDestinationPath:u.path error:nil];[linked addObject:u.path];break;
    }
  }
  return true;
}
-(void)saveProject {
  if(!project)return;
  if(![self writeProject:project clips:clips?:@[] selected:marked.allObjects])
    [self message:@"Projekt konnte nicht gespeichert werden"];
  if(!testing)[NSUserDefaults.standardUserDefaults setObject:project forKey:@"Project"];
}
// Projects from the first version lived in the user defaults. Move them into folders once.
-(void)migrateProjects {
  auto d=NSUserDefaults.standardUserDefaults;
  NSDictionary *old=testing?nil:[d dictionaryForKey:@"Projects"];
  if(!old)return;
  NSDictionary *marks=[d dictionaryForKey:@"ProjectMarks"];
  for(S name in old){
    if(![old[name] isKindOfClass:NSArray.class])return;
    if([NSFileManager.defaultManager fileExistsAtPath:[self projectFile:name].path]){
      if(![self readProject:name])return;
      continue;
    }
    NSMutableArray *urls=[NSMutableArray array];
    for(S p in old[name])if([p isKindOfClass:NSString.class])[urls addObject:[NSURL fileURLWithPath:p]];
    if(![self writeProject:name clips:urls selected:[marks[name] isKindOfClass:NSArray.class]?marks[name]:@[]])return;
  }
  [d removeObjectForKey:@"Projects"];[d removeObjectForKey:@"ProjectMarks"];
}
-(void)clearViewer {
  token++;url=nil;recordID=nil;movie=nullptr;rawPhoto=nullptr;source=nullptr;image=nullptr;audio=nil;loading=false;
  railView.hidden=YES;self.needsDisplay=YES;
}
-(void)openProject:(S)name {
  if(exporting||!name.length)return;
  [self migrateProjects];
  [self stop];[self persist];
  NSDictionary *doc=[self readProject:name];
  if([NSFileManager.defaultManager fileExistsAtPath:[self projectFile:name].path] &&
     ![doc[@"clips"] isKindOfClass:NSArray.class]){
    [self message:@"Projektdatei nicht lesbar. Die Datei bleibt erhalten."];
    if([project isEqual:name])project=nil;
    return;
  }
  project=name;
  NSMutableArray *files=[NSMutableArray array];
  for(NSDictionary *c in [doc[@"clips"] isKindOfClass:NSArray.class]?doc[@"clips"]:@[]){
    if(![c isKindOfClass:NSDictionary.class]||![c[@"path"] isKindOfClass:NSString.class])continue;
    NSURL *u=[NSURL fileURLWithPath:c[@"path"]];
    if(![NSFileManager.defaultManager fileExistsAtPath:u.path])continue;
    [files addObject:u];
    // A project copied from elsewhere brings its settings along.
    S key=entryKey(u);
    if(!testing && [c[@"edit"] isKindOfClass:NSDictionary.class] && ![NSUserDefaults.standardUserDefaults dictionaryForKey:key])
      [NSUserDefaults.standardUserDefaults setObject:c[@"edit"] forKey:key];
  }
  // Start from an empty clip list, so the old project's clips never leak in.
  clips=nil;[marked removeAllObjects];[self clearViewer];
  if(files.count)[self files:files];
  for(S p in [doc[@"selected"] isKindOfClass:NSArray.class]?doc[@"selected"]:@[])
    if([p isKindOfClass:NSString.class] && [[clips valueForKey:@"path"] containsObject:p])[marked addObject:p];
  [self saveProject];
}
-(S)askName:(S)title value:(S)value button:(S)button {
  auto alert=[NSAlert new];alert.messageText=title;
  auto field=[[NSTextField alloc] initWithFrame:{0,0,260,24}];field.placeholderString=@"Name";field.stringValue=value;
  alert.accessoryView=field;[alert addButtonWithTitle:button];[alert addButtonWithTitle:@"Abbrechen"];
  alert.window.initialFirstResponder=field;
  if([alert runModal]!=NSAlertFirstButtonReturn)return nil;
  // The name becomes a folder name: no path separators, no hidden folders.
  S name=[[field.stringValue componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"/:"]] componentsJoinedByString:@"-"];
  name=[name stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" .\n\t"]];
  return name.length?name:nil;
}
-(bool)moveProject:(S)name {
  if(!name || [name isEqual:project])return false;
  if([[self projectNames] containsObject:name]){warn(@"Ein Projekt mit diesem Namen gibt es schon.");return false;}
  auto fm=NSFileManager.defaultManager;
  NSURL *from=[self projectFolder:project],*to=[self projectFolder:name];
  NSError *error;
  if(![fm moveItemAtURL:from toURL:to error:&error]){warn(error.localizedDescription);return false;}
  NSURL *oldFile=[to URLByAppendingPathComponent:[project stringByAppendingPathExtension:@"lichtwerk"]];
  if(![fm moveItemAtURL:oldFile toURL:[self projectFile:name] error:&error]){
    [fm moveItemAtURL:to toURL:from error:nil];
    warn(error.localizedDescription);return false;
  }
  project=name;[self saveProject];self.needsDisplay=YES;
  return true;
}
-(void)renameProject {[self moveProject:[self askName:@"Projekt umbenennen" value:project button:@"Umbenennen"]];}
-(void)deleteProject {
  auto alert=[NSAlert new];
  alert.messageText=[NSString stringWithFormat:@"Projekt „%@“ löschen?",project];
  alert.informativeText=@"Der Projektordner mit der Clipliste und dem Ordner „Exporte“ wird in den Papierkorb gelegt. Die Originalvideos bleiben unberührt.";
  [alert addButtonWithTitle:@"In den Papierkorb"].hasDestructiveAction=YES;[alert addButtonWithTitle:@"Abbrechen"];
  if([alert runModal]!=NSAlertFirstButtonReturn)return;
  NSError *error;
  if(![NSFileManager.defaultManager trashItemAtURL:[self projectFolder:project] resultingItemURL:nil error:&error]){warn(error.localizedDescription);return;}
  project=nil;
  [self openProject:[self projectNames].firstObject?:@"Projekt 1"];
}
-(NSMenu *)projectMenu {
  auto menu=[NSMenu new];
  auto names=[self projectNames];
  for(int n=0;n<names.count;n++){
    auto item=[menu addItemWithTitle:names[n] action:@selector(picked:) keyEquivalent:@""];
    item.target=self;item.tag=5000+n;
    if([names[n] isEqual:project])item.state=NSControlStateValueOn;
  }
  if(names.count)[menu addItem:NSMenuItem.separatorItem];
  for(int tag:{NewProject,RenameProject,RevealProject,DeleteProject}){
    S title=tag==NewProject?@"Neues Projekt …":tag==RenameProject?@"Projekt umbenennen …":tag==RevealProject?@"Projektordner im Finder zeigen":@"Projekt löschen …";
    auto item=[menu addItemWithTitle:title action:@selector(picked:) keyEquivalent:@""];
    item.target=self;item.tag=tag;
  }
  return menu;
}
// ---------- clips inside a project ----------
-(NSArray<NSURL *> *)markedClips {
  return [clips filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSURL *u,id){return [self->marked containsObject:u.path];}]];
}
-(void)toggleMarks:(NSArray<NSURL *> *)list {
  bool all=true;
  for(NSURL *u in list)all=all&&[marked containsObject:u.path];
  for(NSURL *u in list){if(all)[marked removeObject:u.path];else [marked addObject:u.path];}
  [self saveProject];self.needsDisplay=YES;
}
-(void)removeClips:(NSArray<NSURL *> *)list {
  if(exporting || !list.count)return;
  [self stop];[self persist];
  NSUInteger at=url?[clips indexOfObject:url]:NSNotFound;
  NSMutableArray<NSURL *> *rest=[clips mutableCopy];[rest removeObjectsInArray:list];
  for(NSURL *u in list)[marked removeObject:u.path];
  bool lost=url && ![rest containsObject:url];
  clips=rest;
  if(lost){
    if(rest.count)[self selectClip:rest[min(at,rest.count-1)]];else [self clearViewer];
  }
  focusMedia=true;[self saveProject];self.needsDisplay=YES;
}
-(void)addClips:(NSArray<NSURL *> *)list toProject:(S)name {
  if(!name || [name isEqual:project])return;
  NSDictionary *doc=[self readProject:name];
  auto set=[NSMutableOrderedSet orderedSetWithArray:[self paths:doc]];
  [set addObjectsFromArray:[list valueForKey:@"path"]];
  NSMutableArray *urls=[NSMutableArray array];
  for(S p in set)[urls addObject:[NSURL fileURLWithPath:p]];
  if(![self writeProject:name clips:urls selected:[doc[@"selected"] isKindOfClass:NSArray.class]?doc[@"selected"]:@[]]){
    warn(@"Das Projekt konnte nicht gespeichert werden.");return;
  }
  [self message:[NSString stringWithFormat:list.count==1?@"Clip zu „%@“ hinzugefügt":@"%2$lu Clips zu „%1$@“ hinzugefügt",name,list.count]];
}
-(void)pasteInto:(NSArray<NSURL *> *)list {
  if(!hasCopy)return;
  for(NSURL *u in list){
    if([u isEqual:url]){[self activate:PasteLook];continue;}
    S identity=entryKey(u);
    Edit e;double time=0;
    if(!restore(testing?nil:[NSUserDefaults.standardUserDefaults dictionaryForKey:identity],e,time)){
      LW::Movie m;e=Edit();e.choose(0);e.mode=m.open(u)?detect(m):2;
    }
    pasteEdit(e,clipboard);
    if(!testing)[NSUserDefaults.standardUserDefaults setObject:serialize(e,time) forKey:identity];
    labels[u.path]=[NSString stringWithFormat:@"%@   ·   %@",isPhoto(u)?@"Foto":profile(e.mode),catalog[e.look][@"name"]];
  }
  [self saveProject];
  [self message:list.count==1?@"Look eingefügt":[NSString stringWithFormat:@"Look in %lu Clips eingefügt",list.count]];
}
-(void)runBlock:(NSMenuItem *)item {((void(^)(void))item.representedObject)();}
-(NSMenu *)clipMenu:(int)row {
  NSURL *file=clips[row];
  // Like the Finder: a right-click on a selected clip acts on the whole selection.
  NSArray<NSURL *> *list=[marked containsObject:file.path]?[self markedClips]:@[file];
  NSUInteger n=list.count;
  auto menu=[NSMenu new];menu.autoenablesItems=NO;
  auto add=^NSMenuItem *(NSMenu *m,S title,void(^run)(void)){
    auto item=[m addItemWithTitle:title action:@selector(runBlock:) keyEquivalent:@""];
    item.target=self;item.representedObject=run;return item;
  };
  if(n==1 && ![file isEqual:url])add(menu,@"Öffnen",^{[self selectClip:file];});
  bool selected=[marked containsObject:file.path];
  add(menu,selected?(n>1?[NSString stringWithFormat:@"Auswahl der %lu Clips aufheben",n]:@"Auswahl aufheben"):@"Für Export auswählen",^{[self toggleMarks:list];});
  add(menu,n>1?[NSString stringWithFormat:@"%lu Clips exportieren …",n]:@"Exportieren …",^{[self exportList:list folder:n>1];});
  [menu addItem:NSMenuItem.separatorItem];
  add(menu,n>1?[NSString stringWithFormat:@"Kopierten Look in %lu Clips einfügen",n]:@"Kopierten Look einfügen",^{[self pasteInto:list];}).enabled=hasCopy;
  add(menu,@"Im Finder zeigen",^{[NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:list];});
  [menu addItem:NSMenuItem.separatorItem];
  add(menu,@"Alle auswählen",^{for(NSURL *u in self->clips)[self->marked addObject:u.path];[self saveProject];self.needsDisplay=YES;}).enabled=marked.count<clips.count;
  [menu addItem:NSMenuItem.separatorItem];
  auto other=[menu addItemWithTitle:@"Zu Projekt hinzufügen" action:nil keyEquivalent:@""];
  other.submenu=[NSMenu new];
  for(S name in [self projectNames])if(![name isEqual:project])add(other.submenu,name,^{[self addClips:list toProject:name];});
  if(other.submenu.numberOfItems)[other.submenu addItem:NSMenuItem.separatorItem];
  add(other.submenu,@"Neues Projekt …",^{
    S name=[self askName:@"Neues Projekt" value:@"" button:@"Anlegen"];
    if(name && [[self projectNames] containsObject:name]){warn(@"Ein Projekt mit diesem Namen gibt es schon.");return;}
    [self addClips:list toProject:name];
  });
  add(menu,n>1?[NSString stringWithFormat:@"%lu Clips aus Projekt entfernen",n]:@"Aus Projekt entfernen",^{[self removeClips:list];});
  return menu;
}
