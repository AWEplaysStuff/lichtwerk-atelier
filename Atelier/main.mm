#include "Proof.h"
#include "Instruments.h"
#include "Compare.h"
#include "Batch.h"
#include "Player.h"
using namespace atelier;
@class LookRail, LookStrip;
@interface AtelierView : NSView <NSWindowDelegate> {
@public
  Edit edit;
  vector<Edit> history,future;
  NSMutableDictionary *posters,*durations,*labels;
  S recordID;
  dispatch_queue_t mediaJobs;
  bool testing,focusTile,focusMedia,hideClips,peek,hasCopy;
  int priorHit;
  LookRail *railView;
  LookStrip *shelf;
  int drawnLook,drawnTick,arrowFlags;
  bool resetRail,hideLooks;
  Edit clipboard,previous;
  double clipOffset,rowHeight;
  R mediaArea,lookArea;
  int bypass;
  bool precise,rotating,rotaryHover,loupe;
  double lastPulse,rotaryRaw;
  NSPoint rotaryLast;
  bool rotaryMoved;
  int pulseCount;
  S exportLabel,exportETA,exportFile;
  shared_ptr<atomic_bool> stopTiles,stopStrip;
  double lastClick;
  shared_ptr<LW::Movie> movie;
  shared_ptr<atelier::Photo> rawPhoto;  // the open photo; movie is then empty
  shared_ptr<Preview> source;
  shared_ptr<atelier::Image> image;
  NSImage *tiles[18],*strip[12];
  NSURL *url,*saved;
  NSArray<NSURL *> *clips;
  NSMutableSet<NSString *> *marked;
  S project;
  AVPlayer *audio;
  NSTimer *timer;
  dispatch_queue_t work;
  int generation,token,tab,group,compare,hover,stripToken;
  bool running,loading,rendering,pending,zoom,mute,exporting,scrub,mono;
  float split,progress;
  double pos,origin;
  S status;
  shared_ptr<atomic_bool> cancelled;
  StillScreen stillScreen;
  PlayerScreen *overlay;
  shared_ptr<atelier::Player> player;  // GPU playback, while running
  bool noGPU,synced;
  shared_ptr<Develop> stills[2];
  shared_ptr<atelier::Player> retired;  // stays visible until the still replaces it
  CMSampleBufferRef handoff;            // its last frame, the source of that still
  NSURL *handoffURL;  // full size and while dragging; work queue only
  vector<Hit> hits;
  Hit drag;
  R viewer,canvas,displayRect;
  NSPoint spot,lightSpot;
  bool customSpot;
  NSPoint pan,startPan,startPoint;
  NSTrackingArea *tracking;
}
-(void)files:(NSArray<NSURL *> *)files;
-(void)activate:(int)i;
-(void)refresh;
-(void)thumbnails;
-(void)stop;
-(void)retire;
-(void)drawOverlay;
-(void)openProject:(S)name;
-(void)toggleMarks:(NSArray<NSURL *> *)list;
-(NSMenu *)clipMenu:(int)row;
-(S)askName:(S)title value:(S)value button:(S)button;
-(void)renameProject;
-(void)deleteProject;
-(NSArray<S> *)projectNames;
-(NSURL *)projectFolder:(S)name;
-(NSURL *)projectFile:(S)name;
-(NSDictionary *)readProject:(S)name;
-(bool)moveProject:(S)name;
-(void)addClips:(NSArray<NSURL *> *)list toProject:(S)name;
-(NSArray<NSURL *> *)markedClips;
-(void)removeClips:(NSArray<NSURL *> *)list;
-(NSMenu *)projectMenu;
@end
#include "Shelf.inc"
@interface ViewerOverlay : PlayerScreen
@end
@implementation ViewerOverlay
-(void)drawRect:(R)dirty {
  NSAffineTransform *transform=[NSAffineTransform transform];
  [transform translateXBy:-self.frame.origin.x yBy:-self.frame.origin.y];
  [transform concat];
  [(AtelierView *)self.superview drawOverlay];
}
@end
@implementation AtelierView
-(BOOL)isFlipped{return YES;}
-(BOOL)acceptsFirstResponder{return YES;}
-(instancetype)initWithFrame:(R)r {
  if((self=[super initWithFrame:r])){
    testing=[NSProcessInfo.processInfo.arguments containsObject:@"--test"];
    if(!testing){
      [NSUserDefaults.standardUserDefaults addSuiteNamed:@"de.lichtwerk.atelier.v12"];
      [NSUserDefaults.standardUserDefaults addSuiteNamed:@"de.lichtwerk.atelier.next"];
    }
    posters=[NSMutableDictionary dictionary];durations=[NSMutableDictionary dictionary];labels=[NSMutableDictionary dictionary];
    mediaJobs=dispatch_queue_create("lichtwerk.atelier.thumbnails",DISPATCH_QUEUE_SERIAL);
    split=.5;edit.choose(0);hover=-1;
    marked=[NSMutableSet set];
    project=testing?@"Test":[NSUserDefaults.standardUserDefaults stringForKey:@"Project"]?:@"Projekt 1";
    work=dispatch_queue_create("lichtwerk.atelier",dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL,QOS_CLASS_USER_INITIATED,0));
    shelf=[[LookStrip alloc] initWithFrame:{0,0,1,112}];
    shelf.owner=self;shelf.highlight=-1;drawnLook=-1;
    railView=[[LookRail alloc] initWithFrame:{0,0,1,112}];
    railView.hidden=YES;railView.drawsBackground=NO;
    railView.hasHorizontalScroller=NO;
    railView.verticalScrollElasticity=NSScrollElasticityNone;
    railView.horizontalScrollElasticity=NSScrollElasticityAutomatic;
    railView.documentView=shelf;
    railView.contentView.postsBoundsChangedNotifications=YES;
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(railChanged:) name:NSViewBoundsDidChangeNotification object:railView.contentView];
    [self addSubview:railView];
    stillScreen.attach(self);
    overlay=[[ViewerOverlay alloc] initWithFrame:NSZeroRect];
    [self addSubview:overlay];
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
  }
  return self;
}
-(void)updateTrackingAreas {
  [super updateTrackingAreas];
  if(tracking)[self removeTrackingArea:tracking];
  tracking=[[NSTrackingArea alloc]initWithRect:NSZeroRect options:NSTrackingInVisibleRect|NSTrackingMouseMoved|NSTrackingActiveInKeyWindow|NSTrackingMouseEnteredAndExited owner:self userInfo:nil];
  [self addTrackingArea:tracking];
}
-(void)hit:(int)action rect:(R)r {hits.push_back({r,action});}
-(void)button:(S)label symbol:(S)symbol rect:(R)r action:(int)i style:(int)style {
  bool hot=hover==i;
  int fg=style==2?bg:style==3?key:style==4?0x606166:style==0&&!hot?sub:ink;
  if(style==2)box(r,hot?pale:key,8);
  else if(style==3)box(r,0x44332a,7);
  else if(style==1||hot) box(r,hot?0x38393d:control,7);
  if(style!=4)[self hit:i rect:r];
  double x=NSMidX(r),y=NSMidY(r);
  if(symbol&&label){
    icon(symbol,r.origin.x+17,y,13,fg);
    text(label,{r.origin.x+31,r.origin.y,r.size.width-35,r.size.height},12.5,fg,.27);
  }else if(symbol)icon(symbol,x,y,14,fg);
  else text(label,r,12.5,fg,.24,NSTextAlignmentCenter);
}
-(void)windowDidChangeScreen:(NSNotification *)note {self.needsDisplay=YES;}
-(void)drawOverlay {
  R r=displayRect;
  double iw=r.size.width,ih=r.size.height,mid=NSMidX(canvas);
  [NSGraphicsContext saveGraphicsState];
  [path(viewer,5) addClip];
  if(compare==1){
    double x=viewer.origin.x+split*viewer.size.width;
    box({x-1,viewer.origin.y,2,viewer.size.height},ink);
    box({x-15,NSMidY(viewer)-15,30,30},ink,15);
    icon(@"arrow.left.and.right",x,NSMidY(viewer),13,bg);
    for(int j=0;j<2;j++){
      R tag={j?NSMaxX(viewer)-160:viewer.origin.x+12,viewer.origin.y+12,148,26};
      if(viewer.size.width<330)break;
      box(tag,bg,6,.82);
      text(j?[NSString stringWithFormat:@"B   %@",catalog[edit.look][@"name"]]:@"A   Neutral",tag,12,ink,.26,NSTextAlignmentCenter);
    }
  }
  [NSGraphicsContext restoreGraphicsState];
  if(loupe&&customSpot&&(tab==2||tab==3)){
    double u=r.origin.x+spot.x*iw,v=r.origin.y+spot.y*ih;
    if(NSPointInRect(NSPoint{u,v},viewer)){
      strokeBox({u-11,v-11,22,22},bg,11,3);
      strokeBox({u-11,v-11,22,22},key,11,1.5);
    }
  }
  if(status||loading||bypass){
    R msg={mid-183,NSMaxY(viewer)-44,366,32};
    box(msg,bg,8,.95);
    text(loading?@"Wird geöffnet …":bypass?@"Effekt ausgeblendet   ·   ⌥ loslassen":status,msg,13,ink,.25,NSTextAlignmentCenter);
  }
}
#define B(label,sym,x,y,w,h,act,sty) [self button:label symbol:sym rect:NSMakeRect(x,y,w,h) action:(act) style:(sty)]
#include "Inspector.inc"
#include "Browsers.inc"
-(void)drawRect:(R)rect {
  hits.clear();
  double w=self.bounds.size.width,h=self.bounds.size.height;
  double side=round(clamp(w*.235,316.,376.)),rail=hideClips?0:round(clamp(w*.131,160.,210.));
  double left=w-side,width=left-rail;
  box(self.bounds,bg);
  box({0,0,w,60},panel);
  box({0,59,w,1},border);
  mark(104,29,23);
  text(@"Atelier",{124,11,90,36},18,ink,.45);
  B(@"Öffnen",@"folder",212,13,90,32,Open,1);
  if(image) B(nil,@"sidebar.left",316,13,34,32,HideClips,hideClips?0:1);
  if (!image) {
    stillScreen.screen.hidden=YES;overlay.hidden=YES;
    double x=w/2,y=h*.49;
    box({x-328,y-186,656,372},panel,24);
    strokeBox({x-328,y-186,656,372},border,24);
    for(int i=0;i<5;i++){
      double xx=x-95+40*i;
      box({xx,y-129+abs(i-2)*9.,30,90.-abs(i-2)*18.},(int[]){0x754246,0xd97550,0xffac78,0xffdaae,0xf9eedc}[i],15);
    }
    text(loading?@"Wird geöffnet …":@"Video hier ablegen",{x-300,y-16,600,42},29,ink,.42,NSTextAlignmentCenter);
    text(@"Videos, RAW-Fotos oder einen ganzen Ordner hineinziehen.",{x-300,y+32,600,26},14,sub,0,NSTextAlignmentCenter);
    if(!loading)B(@"Video auswählen",nil,x-91,y+88,182,43,Open,2);
    double tw=min(360.,[project sizeWithAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:13 weight:.34]}].width);
    [self projectPill:{x-(tw+62)/2,y+142,tw+62,30}];
    text(@"LICHTWERK    /    ATELIER",{x-200,h-60,400,24},11,sub,.4,NSTextAlignmentCenter);
    return;
  }
  text(url.lastPathComponent,{360,12,w-712,34},13,ink,.26,NSTextAlignmentCenter);
  if(clips.count>1){
    icon(@"chevron.down",w-343,29,11,sub);
    [self hit:Clip rect:{355,10,w-680,38}];
  }
  B(nil,@"arrow.uturn.backward",w-311,13,31,32,Undo,history.empty()?4:0);
  B(nil,@"arrow.uturn.forward",w-278,13,31,32,Redo,future.empty()?4:0);
  if(rawPhoto)B(rawPhoto->raw?@"RAW":@"Foto",@"camera.aperture",w-235,13,100,32,Input,4);
  else B(movie && movie->hdrTransfer?(movie->hdrTransfer==1?@"HLG":@"PQ"):profile(edit.mode),@"camera.aperture",w-235,13,100,32,Input,1);
  if(clips.count>1){
    box({w-122,13,101,32},hover==Save||hover==ExportMenu?pale:key,8);
    text(@"Export",{w-122,13,71,32},13,bg,.32,NSTextAlignmentCenter);
    box({w-51,18,1,22},bg,0,.24);
    icon(@"chevron.down",w-36,29,11,bg);
    [self hit:Save rect:{w-122,13,71,32}];[self hit:ExportMenu rect:{w-51,13,30,32}];
  }else B(@"Export",@"square.and.arrow.up",w-122,13,101,32,Save,2);
  [self inspector:left width:side height:h];
  if(rail)[self library:rail height:h];else mediaArea=NSZeroRect;
  [self looksAt:rail width:width height:h];
  double mid=rail+width/2;
  if(rawPhoto)text([NSString stringWithFormat:@"%d × %d",rawPhoto->w,rawPhoto->h],
    {rail+18,71,180,33},12,sub,.15,NSTextAlignmentLeft,true);
  else text([NSString stringWithFormat:width>677?@"%d × %d   ·   %.2f fps":@"%d × %d",source->w,source->h,movie->fps],
    {rail+18,71,180,33},12,sub,.15,NSTextAlignmentLeft,true);
  box({mid-116,71,232,34},panel,9);
  for(int j=0;j<3;j++){
    S label=@[@"Look",@"Teilen",@"Neutral"][j];
    B(label,nil,mid-113+j*76,74,74,28,LookView+j,compare==j?1:0);
  }
  B(@"Grau",nil,left-153,73,55,30,BW,mono?3:0);
  B(zoom?@"Einpassen":@"1 : 1",nil,left-94,73,72,30,Zoom,zoom?3:0);
  double bottom=h+(hideLooks?115:0);
  canvas={rail+14,113,width-28,bottom-380};
  double scale=zoom?1./max(1.,self.window.backingScaleFactor):
      min(canvas.size.width/source->w,canvas.size.height/source->h);
  double iw=source->w*scale,ih=source->h*scale;
  double dx=max(0.,(iw-canvas.size.width)/2),dy=max(0.,(ih-canvas.size.height)/2);
  pan.x=clamp(pan.x,-dx,dx);pan.y=clamp(pan.y,-dy,dy);
  R r={mid-iw/2+pan.x,NSMidY(canvas)-ih/2+pan.y,iw,ih};
  displayRect=r;viewer=NSIntersectionRect(r,canvas);
  [NSGraphicsContext saveGraphicsState];
  [path(viewer,5) addClip];
  if(player)[self placePlayer:r];
  bool waiting=!player||!player->hasPresented;
  if(player&&!waiting&&retired)[self retire];
  bool hdr=player?player->edr:edrAvailable(self)&&image->hdrAfter&&image->hdrBefore;
  bool extended=hdr && !exporting && waiting;
  bool neutral=peek||compare==2;
  stillScreen.show(viewer,r,extended?(neutral?image->hdrBefore:image->hdrAfter):nil,
                   extended&&compare==1?image->hdrBefore:nil,split);
  if(waiting&&!extended)picture(neutral?image->before:image->after,r);
  if(!zoom && compare==0)[self hit:Peek rect:viewer];
  if(zoom)[self hit:Pan rect:viewer];
  if(compare==1){
    double x=viewer.origin.x+split*viewer.size.width;
    [NSGraphicsContext saveGraphicsState];
    NSRectClip({viewer.origin.x,viewer.origin.y,split*viewer.size.width,viewer.size.height});
    if(waiting&&!extended)picture(image->before,r);
    [NSGraphicsContext restoreGraphicsState];
    [self hit:Wipe rect:zoom?R{x-17,viewer.origin.y,34,viewer.size.height}:viewer];
  }
  [NSGraphicsContext restoreGraphicsState];
  if((status||loading||bypass)&&saved&&!bypass)[self hit:Reveal rect:{mid-183,NSMaxY(viewer)-44,366,32}];
  overlay.frame=canvas;
  overlay.hidden=exporting||!(compare==1||loupe||status||loading||bypass);
  if(!overlay.hidden)overlay.needsDisplay=YES;
  double sy=bottom-205,sw=width-36,sx=rail+18;
  if(rawPhoto){
    // Photos have no time: the camera and exposure take the transport's place.
    S about=rawPhoto->camera.length?[NSString stringWithFormat:@"%@   ·   %@",rawPhoto->camera,rawPhoto->info]:rawPhoto->info;
    text(about,{sx,bottom-245,sw,22},12.5,sub,.18,NSTextAlignmentCenter);
    text(hdr?@"HDR":@"sRGB",{left-150,bottom-251,88,32},12,sub,.1,NSTextAlignmentRight);
  }else{
  box({sx,sy,sw,30},panel,6);
  [NSGraphicsContext saveGraphicsState];[path({sx,sy,sw,30},6) addClip];
  for(int j=0;j<12;j++) picture(strip[j],{sx+j*sw/12,sy,sw/12+.25,30});
  box({sx,sy,sw,30},bg,0,.24);
  [NSGraphicsContext restoreGraphicsState];
  double head=sx+sw*pos/movie->duration;
  box({head-1,sy-4,2,39},key);
  box({head-5,sy-4,10,6},key,2);
  [self hit:Seek rect:{sx,sy-6,sw,42}];
  text(stamp(pos),{sx,bottom-251,77,32},13,ink,.34,NSTextAlignmentLeft,true);
  text([@" /  " stringByAppendingString:stamp(movie->duration)],{sx+65,bottom-251,103,32},12,sub,0,NSTextAlignmentLeft,true);
  B(nil,@"backward.end.fill",mid-69,bottom-252,35,34,Prev,0);
  box({mid-17,bottom-252,34,34},ink,17);
  icon(running?@"pause.fill":@"play.fill",mid,bottom-235,14,bg);
  [self hit:Play rect:{mid-20,bottom-254,40,38}];
  B(nil,@"forward.end.fill",mid+34,bottom-252,35,34,Next,0);
  if(audio) B(nil,mute?@"speaker.slash.fill":@"speaker.wave.2.fill",left-51,bottom-251,36,32,Speaker,0);
  text(hdr?@"HDR":@"Rec.709",{left-150,bottom-251,88,32},12,sub,.1,NSTextAlignmentRight);
  }
  if(exporting){
    hits.clear();
    box(self.bounds,0x000000,0,.63);
    R modal={w/2-222,h/2-99,444,198};
    box(modal,panel,18);strokeBox(modal,border,18);
    text(exportLabel,{w/2-192,h/2-77,280,30},19,ink,.35);
    text([NSString stringWithFormat:@"%.0f %%",100*progress],{w/2+86,h/2-77,106,30},17,key,.3,NSTextAlignmentRight,true);
    text(exportETA,{w/2-192,h/2+38,252,34},13,sub);
    text(exportFile,{w/2-192,h/2-43,392,25},13,sub);
    box({w/2-192,h/2+1,384,5},border,3);
    box({w/2-192,h/2+1,384*progress,5},key,3);
    B(@"Abbrechen",nil,w/2+82,h/2+38,110,34,Cancel,1);
  }
}
#undef B
-(void)focusLook {
  if(group && (edit.look>=8)!=(group==2))group=0;
  focusTile=true;
}
#include "Session.inc"
-(void)timeline {
  auto file=url;int mode=edit.mode;int ticket=++stripToken;
  if(stopStrip)stopStrip->store(true);
  auto cancel=stopStrip=make_shared<atomic_bool>(false);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
    // Each position needs its own seek: four decoders side by side.
    dispatch_apply(4,dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^(size_t part){
    LW::Movie m;
    if(!m.open(file))return;
    for(int i=int(part);i<12;i+=4)@autoreleasepool{
      if(cancel->load())return;
      auto p=m.read(m.duration*(i+.33)/12);
      if(!p)continue;
      auto mini=LW::reduce(*p,188);
      auto im=LW::display(mini.neutral(mode),mini.w,mini.h);
      dispatch_async(dispatch_get_main_queue(),^{
        if(ticket==self->stripToken){self->strip[i]=im;self.needsDisplay=YES;}
      });
    }
    });
  });
}
-(void)thumbnails {
  if(!source || running || scrub)return;
  auto p=source;auto e=edit;
  int ticket=++generation;
  if(stopTiles)stopTiles->store(true);
  auto cancel=stopTiles=make_shared<atomic_bool>(false);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{
    auto mini=LW::reduce(*p,240);
    NSMutableArray *all=[NSMutableArray array];
    Edit options=e;
    for(int i=0;i<18;i++){
      if(cancel->load())return;
      options.choose(i);
      [all addObject:LW::display(options.render(mini),mini.w,mini.h)];
    }
    dispatch_async(dispatch_get_main_queue(),^{
      if(ticket!=self->generation)return;
      for(int i=0;i<18;i++)self->tiles[i]=all[i];
      self->shelf.needsDisplay=YES;
      self.needsDisplay=YES;
    });
  }});
}
-(void)refresh {
  self.needsDisplay=YES;
  if(!source || loading || player)return;
  if(rendering){pending=true;return;}
  rendering=true;pending=false;
  int ticket=token;
  auto e=edit;auto m=movie;auto p=source;auto still=rawPhoto;
  bool audition=bypass!=0;
  if(audition)bypassTool(e,bypass);
  double t=pos;
  bool fast=running || scrub || drag.action>=Slide;
  bool grey=mono;
  CMSampleBufferRef frame=handoff;handoff=nullptr;
  if(frame && ![handoffURL isEqual:url]){CFRelease(frame);frame=nullptr;}
  dispatch_async(work,^{@autoreleasepool{
    shared_ptr<Preview> current;
    if(still)current=still->develop(e,fast?1050:PhotoSide);  // RAW settings act here, cached otherwise
    else if(frame){current=unpack(*m,frame);CFRelease(frame);}  // the frame playback stopped on: no seek
    if(!current && !still)current=fabs(t-m->last)>.5/m->fps?m->read(t):p;
    auto output=make_shared<atelier::Image>();
    auto &slot=self->stills[fast];
    if(!slot)slot=Develop::forStills();
    auto gpu=slot;
    Still render=gpu?Still([gpu](const Preview &p,const Edit &x){return gpu->still(p,x);}):nullptr;
    if(current){
      auto mode=still?PreviewMode::Photo:m->hdrTransfer?PreviewMode::HDR:PreviewMode::Camera;
      if(fast && !still){
        auto small=LW::reduce(*current,1050);
        output->make(small,e,grey,render,mode);
      }else output->make(*current,e,grey,render,mode);
    }
    dispatch_async(dispatch_get_main_queue(),^{
      self->rendering=false;
      if(!self->player)[self retire];
      if(ticket==self->token && !self->loading){
        if(!current){[self stop];self->status=@"Bild nicht lesbar";self->pending=false;}
        else {
          if(current!=self->source)self->lightSpot=brightEdge(*current,e.mode);
          self->source=current;
          self->image=output;
          if(!fast && !audition && !self->pending && !still)[self thumbnails];
        }
        self.needsDisplay=YES;
      }
      if(self->pending)[self refresh];
    });
  }});
}
-(void)stop {
  [timer invalidate];timer=nil;[audio pause];running=false;
  if(player){
    player->end();
    [self retire];
    retired=player;player=nullptr;
    if((handoff=retired->last())){
      double t=CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(handoff))-movie->start;
      if(fabs(t-pos)<2/movie->fps)pos=t,handoffURL=url;  // pause where the picture stopped
      else {CFRelease(handoff);handoff=nullptr;}
    }
    // Fallback if no still follows (e.g. another clip opens).
    auto gone=retired;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),dispatch_get_main_queue(),^{
      if(self->retired==gone)[self retire];
    });
  }
  noGPU=false;
}
-(void)retire {
  if(retired){retired->hide();retired=nullptr;}
}
-(Player::View)playerView {
  Player::View v;
  v.edit=edit;
  if(bypass)bypassTool(v.edit,bypass);
  v.compare=compare;v.peek=peek;v.grey=mono;v.split=split;
  return v;
}
-(void)startPlayer:(bool)clock {
  double vsync=self.window.screen?self.window.screen.minimumRefreshInterval:1/60.;
  player=Player::start(self,retired?retired->screen:stillScreen.screen,url,[self playerView],pos,clock?-1:origin,vsync);
  synced=!clock;
  if(!player)noGPU=true;
  self.needsDisplay=YES;
}
-(void)placePlayer:(R)r {
  auto v=[self playerView];
  v.line=source->w/r.size.width;  // a two-point split line
  player->set(v);
  player->place(viewer,r);
}
-(void)tick:(NSTimer *)timer {
  if(!running)return;
  if(player && player->failed){
    player->end();player->hide();player=nullptr;noGPU=true;
    if(!synced){
      origin=CACurrentMediaTime()-pos;
      [audio seekToTime:CMTimeMakeWithSeconds(pos+movie->start,60000)];
      [audio play];
    }
  }
  if(player && !player->ready)return;
  if(player && !synced){
    // Start the sound at the host time of the player's first frame.
    origin=player->origin;synced=true;
    audio.automaticallyWaitsToMinimizeStalling=NO;
    [audio setRate:1 time:CMTimeMakeWithSeconds(pos+movie->start,60000)
        atHostTime:CMTimeMakeWithSeconds(origin+pos,1000000000)];
  }
  pos=max(0.,CACurrentMediaTime()-origin);
  if(pos>=movie->duration){
    pos=0;[self stop];[self refresh];return;
  }
  if(!player && !noGPU && Develop::supports(edit) && !rendering)[self startPlayer:false];
  if(player){self.needsDisplay=YES;return;}
  if(!rendering)[self refresh];
}
-(void)remember {
  if(history.size()>=80)history.erase(history.begin());
  history.push_back(edit);future.clear();
}
-(void)message:(S)msg {
  status=msg;self.needsDisplay=YES;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC),dispatch_get_main_queue(),^{
    if(self->status==msg){self->status=nil;self.needsDisplay=YES;}
  });
}
#include "ExportPanel.inc"
-(void)menu:(NSArray *)titles base:(int)base point:(NSPoint)pt {
  auto menu=[NSMenu new];
  for(S title in titles){
    auto item=[menu addItemWithTitle:title action:@selector(picked:) keyEquivalent:@""];
    item.target=self;item.tag=base++;
  }
  [menu popUpMenuPositioningItem:nil atLocation:pt inView:self];
}
-(void)picked:(NSMenuItem *)item {[self activate:int(item.tag)];}
-(void)activate:(int)i {
  if(i==Cancel && exporting){cancelled->store(true);return;}
  if(exporting)return;
  [self audition:0];
  if(i==Open){
    [self stop];
    auto p=[NSOpenPanel openPanel];p.allowsMultipleSelection=YES;p.canChooseDirectories=YES;p.allowedContentTypes=@[UTTypeMovie,UTTypeImage,[UTType typeWithFilenameExtension:@"lichtwerk"]];
    if([p runModal]==NSModalResponseOK)[self files:p.URLs];
    return;
  }
  if(i==Projects){
    NSPoint at=image?NSPoint{12,104}:NSPoint{self.bounds.size.width/2-90,self.bounds.size.height*.49+176};
    [[self projectMenu] popUpMenuPositioningItem:nil atLocation:at inView:self];return;
  }
  if(i==NewProject){S name=[self askName:@"Neues Projekt" value:@"" button:@"Anlegen"];if(name)[self openProject:name];return;}
  if(i==RenameProject){[self renameProject];return;}
  if(i==DeleteProject){[self deleteProject];return;}
  if(i==RevealProject){[self saveProject];[NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[self projectFile:project]]];return;}
  if(i==ClearMarks){[marked removeAllObjects];[self saveProject];self.needsDisplay=YES;return;}
  if(i>=5000){
    auto names=[self projectNames];
    if(i-5000<names.count)[self openProject:names[i-5000]];
    return;
  }
  if(!source || loading)return;
  self.needsDisplay=YES;
  if(i==Save||i==SaveAll){[self exportClips:i==SaveAll];return;}
  if(i==ExportMenu){
    NSMenu *menu=[NSMenu new];
    for(int id:{Save,SaveAll}){
      S name=id==Save?@"Aktuellen Clip exportieren …":marked.count?[NSString stringWithFormat:@"%lu ausgewählte Clips exportieren …",marked.count]:[NSString stringWithFormat:@"Alle %lu Clips exportieren …",clips.count];
      auto entry=[menu addItemWithTitle:name action:@selector(picked:) keyEquivalent:@""];
      entry.tag=id;entry.target=self;
    }
    [menu popUpMenuPositioningItem:nil atLocation:{self.bounds.size.width-224,51} inView:self];return;
  }
  if(i==Reveal && saved){[NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[saved]];return;}
  if(i==Clip){[self menu:[clips valueForKey:@"lastPathComponent"] base:1000 point:{self.bounds.size.width/2-110,55}];return;}
  if(i>=3000 && i<4000){if(i-3000<clips.count)[self toggleMarks:@[clips[i-3000]]];return;}
  if(i>=1000){
    if(i-1000<clips.count)[self selectClip:clips[i-1000]];return;
  }
  if(rawPhoto && (i==Input||i==Play||i==Prev||i==Next||i==Speaker))return;  // nothing to play in a photo
  if(i==Input){
    if(movie && movie->hdrTransfer){[self message:edrAvailable(self)?@"HDR-Eingang   ·   HDR-Vorschau":@"HDR-Eingang   ·   SDR-Vorschau"];return;}
    [self menu:@[@"OPPO O-Log2",@"OPPO O-Log",@"Rec.709 · bereits entwickelt"] base:500 point:{self.bounds.size.width-240,53}];return;
  }
  if(i==Play){
    if(running){[self stop];[self refresh];return;}
    if(pos>=movie->duration-.02)pos=0;
    origin=CACurrentMediaTime()-pos;running=true;
    if(Develop::supports(edit))[self startPlayer:true];
    if(!player){
      [audio seekToTime:CMTimeMakeWithSeconds(pos+movie->start,60000) toleranceBefore:kCMTimeZero toleranceAfter:kCMTimeZero];
      [audio play];
    }
    timer=[NSTimer scheduledTimerWithTimeInterval:1./60 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    return;
  }
  if(i==Speaker){audio.muted=mute=!mute;return;}
  if(i==Prev||i==Next){[self stop];pos=clamp(pos+(i==Prev?-1:1)/movie->fps,0.,movie->duration);[self refresh];return;}
  if(i>=LookView && i<=Before){compare=i-LookView;return;}
  if(i==Zoom){zoom=!zoom;pan=NSZeroPoint;return;}
  if(i==BW){mono=!mono;[self refresh];return;}
  if(i==AutoSpot){customSpot=false;loupe=false;return;}
  if(i==ToggleLoupe){loupe=!loupe;return;}
  if(i==ToggleLooks){hideLooks=!hideLooks;self.needsDisplay=YES;return;}
  if(i==HideClips){hideClips=!hideClips;focusMedia=true;focusTile=true;return;}
  if(i>=TabLooks && i<=TabFilm){tab=i-TabLooks;return;}
  if(i==TabTexture){tab=3;return;}
  if(i==TabRaw){tab=4;return;}
  if(i==Mood||i==Film||i==AllLooks){group=i==Film?2:i==Mood?1:0;resetRail=true;focusTile=false;return;}
  if(i==PrevPage||i==NextPage){double pitch=shelf.pitch,steps=max(1.,floor(railView.contentSize.width/pitch)-1);
    [railView advance:(i==NextPage?1:-1)*steps*pitch];return;}
  if(i==CopyLook){clipboard=edit;hasCopy=true;[self message:@"Look und Einstellungen kopiert"];return;}
  if(i==PasteLook){
    if(!hasCopy){[self message:@"Zuerst einen Look mit ⌘C kopieren"];return;}
    [self remember];pasteEdit(edit,clipboard);[self focusLook];[self refresh];[self persist];return;
  }
  int old=edit.mode;
  if(i==Undo||i==Redo){
    auto &from=i==Undo?history:future;
    if(from.empty())return;
    (i==Undo?future:history).push_back(edit);
    edit=from.back();from.pop_back();
    [self focusLook];
  } else if(i>=500 && i<503) {
    [self remember];edit.mode=i-500;edit.fit=Fit();edit.photoName=nil;
  } else if(i==Reset) {
    [self remember];int id=edit.look;Edit kept=edit;edit=Edit();edit.mode=old;edit.choose(id);
    std::copy(kept.v+RawTemp,kept.v+Dials,edit.v+RawTemp);  // the look resets, the RAW development stays
  } else if(i>=Pick && i<Pick+18){
    [self remember];edit.choose(i-Pick);if(compare==2)compare=0;
  } else if(i==Ref){
    [self stop];
    auto p=[NSOpenPanel openPanel];p.allowedContentTypes=@[UTTypeImage];
    if([p runModal]!=NSModalResponseOK)return;
    auto mini=LW::reduce(*source,512);
    Fit fit{Stats(mini.neutral(old)),Stats(photo(p.URL)),true};
    if(!fit.src.q[4]||!fit.dst.q[4]){warn(@"Das Bild enthält zu wenig Helligkeitsunterschiede.");return;}
    [self remember];edit.fit=fit;edit.photoName=p.URL.lastPathComponent;
    [self message:edit.photoName];
  } else if(i==Clear){
    [self remember];edit.fit=Fit();edit.photoName=nil;
  } else return;
  if(old!=edit.mode){lightSpot=brightEdge(*source,edit.mode);[self timeline];}
  [self persist];[self refresh];
}
-(Hit)at:(NSPoint)p {
  for(auto it=hits.rbegin();it!=hits.rend();it++)if(NSPointInRect(p,it->r))return *it;
  return {};
}
-(void)audition:(int)action {
  if(bypass==action)return;
  bypass=action;
  [self refresh];
}
-(void)flagsChanged:(NSEvent *)e {
  bool enabled=(e.modifierFlags&NSEventModifierFlagOption)&&!drag.action&&!loading&&!exporting&&compare!=2;
  [self audition:enabled && parameter(hover)>=0?hover:0];
}
-(void)windowDidResignKey:(NSNotification *)n {
  if(drag.action)[self endGesture:nil];
  [self audition:0];
}
-(void)mouseMoved:(NSEvent *)e {
  auto h=[self at:[self convertPoint:e.locationInWindow fromView:nil]];
  int highlight=railView.hidden?-1:[shelf indexAt:[shelf convertPoint:e.locationInWindow fromView:nil]];
  if(highlight!=shelf.highlight){shelf.highlight=highlight;shelf.needsDisplay=YES;}
  bool onDial=isRotary(h,[self convertPoint:e.locationInWindow fromView:nil]);
  if(hover!=h.action||rotaryHover!=onDial){rotaryHover=onDial;hover=h.action;self.needsDisplay=YES;}
  [self flagsChanged:e];
  if(highlight>=0)[NSCursor.pointingHandCursor set];
  else if(rotaryHover)[NSCursor.openHandCursor set];
  else if(hover>=Balance && hover<=HighNode)[NSCursor.crosshairCursor set];
  else if(hover==Wipe||hover==Seek||(hover>=Slide && hover<Slide+Dials))[NSCursor.resizeLeftRightCursor set];
  else if(hover==Pan)[NSCursor.openHandCursor set];
  else if(hover)[NSCursor.pointingHandCursor set];else [NSCursor.arrowCursor set];
}
-(void)mouseExited:(NSEvent *)e {shelf.highlight=-1;shelf.needsDisplay=YES;hover=0;[self audition:0];self.needsDisplay=YES;[NSCursor.arrowCursor set];}
#include "Gestures.inc"
-(NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {return exporting?NSDragOperationNone:NSDragOperationCopy;}
-(BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
  NSArray *files=[sender.draggingPasteboard readObjectsForClasses:@[NSURL.class]
     options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}];
  if(!files.count)return NO;
  [self files:files];return YES;
}
-(void)keyDown:(NSEvent *)e {
  switch(e.keyCode){
    case 49:[self activate:Play];break;
    case 125:case 126:
      if(source && !exporting && !loading && clips.count) {
        int n=(int)clips.count,idx=(int)[clips indexOfObject:url];
        [self activate:1000+(idx+(e.keyCode==125?1:n-1))%n];
      }
      break;
    case 123:case 124:
      if(e.modifierFlags&NSEventModifierFlagOption)[self activate:e.keyCode==123?Prev:Next];
      else if(source && !exporting && !loading){
        [self activate:Pick+(edit.look+(e.keyCode==123?17:1))%18];[self focusLook];
      }
      break;
    case 5:[self activate:BW];break;
    case 9:[self activate:compare==1?LookView:Split];break;
    case 53:if(exporting)[self activate:Cancel];else if(zoom)[self activate:Zoom];else [self activate:LookView];break;
    default:[super keyDown:e];break;
  }
}
-(BOOL)windowShouldClose:(id)sender {
  if(exporting){NSBeep();return NO;}return YES;
}
-(void)windowWillClose:(NSNotification *)n {[self persist];[self stop];}
@end

@interface Atelier : NSObject<NSApplicationDelegate,NSMenuDelegate>{
  NSWindow *window;
  AtelierView *v;
  NSArray *initial;
}
@end
@implementation Atelier
-(void)action:(NSMenuItem *)item {
  if(item.tag==Haptic){
    item.state=item.state==NSControlStateValueOn?NSControlStateValueOff:NSControlStateValueOn;
    [NSUserDefaults.standardUserDefaults setBool:item.state==NSControlStateValueOff forKey:@"NoHaptics"];
  }else [v activate:int(item.tag)];
}
-(void)application:(NSApplication *)app openURLs:(NSArray<NSURL *> *)files {
  if(v)[v files:files];else initial=files;
}
-(void)menuNeedsUpdate:(NSMenu *)menu {
  [menu removeAllItems];
  auto fresh=[v projectMenu];
  for(NSMenuItem *item in fresh.itemArray.copy){[fresh removeItem:item];[menu addItem:item];}
}
-(BOOL)validateMenuItem:(NSMenuItem *)item {
  if(item.tag==SaveAll)item.title=v && v->marked.count?[NSString stringWithFormat:@"%lu ausgewählte Clips exportieren …",v->marked.count]:@"Alle Clips exportieren …";
  return YES;
}
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app{return YES;}
-(NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
  if(v && v->exporting){NSBeep();return NSTerminateCancel;}[v persist];return NSTerminateNow;
}
-(void)applicationDidFinishLaunching:(NSNotification *)n {
  if(!atelier::loadCatalog()){warn(@"Die Look-Dateien fehlen.");[NSApp terminate:nil];return;}
  auto menu=[NSMenu new];
  auto section=[&](S name){
    auto item=[menu addItemWithTitle:name action:nil keyEquivalent:@""];
    return item.submenu=[[NSMenu alloc] initWithTitle:name];
  };
  auto command=[&](NSMenu *m,S label,S key,int action){
    auto item=[m addItemWithTitle:label action:@selector(action:) keyEquivalent:key];item.tag=action;item.target=self;
  };
  auto app=section(@"Atelier");
  [app addItemWithTitle:@"Über Lichtwerk Atelier" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
  [app addItemWithTitle:@"Atelier ausblenden" action:@selector(hide:) keyEquivalent:@"h"];
  [app addItemWithTitle:@"Atelier beenden" action:@selector(terminate:) keyEquivalent:@"q"];
  auto file=section(@"Ablage");
  command(file,@"Video öffnen …",@"o",Open);
  command(file,@"Aktuellen Clip exportieren …",@"e",Save);
  command(file,@"Alle Clips exportieren …",@"E",SaveAll);
  [file addItemWithTitle:@"Schließen" action:@selector(performClose:) keyEquivalent:@"w"];
  auto projects=section(@"Projekte");projects.delegate=self;
  auto change=section(@"Bearbeiten");
  command(change,@"Rückgängig",@"z",Undo);command(change,@"Wiederholen",@"Z",Redo);
  command(change,@"Look kopieren",@"c",CopyLook);
  command(change,@"Look einfügen",@"v",PasteLook);
  command(change,@"Look zurücksetzen",@"r",Reset);
  auto view=section(@"Ansicht");
  command(view,@"Look",@"1",LookView);command(view,@"Vergleichen",@"2",Split);
  command(view,@"Neutral",@"3",Before);command(view,@"Graustufen",@"g",BW);
  command(view,@"1 : 1 / Einpassen",@"0",Zoom);
  command(view,@"Trackpad-Feedback",@"",Haptic);
  view.itemArray.lastObject.state=[NSUserDefaults.standardUserDefaults boolForKey:@"NoHaptics"]?NSControlStateValueOff:NSControlStateValueOn;
  NSApp.mainMenu=menu;
  auto area=NSScreen.mainScreen.visibleFrame;
  auto args=NSProcessInfo.processInfo.arguments;
  bool testing=[args containsObject:@"--test"];
  R frame={0,0,min(1510.,area.size.width-44),min(940.,area.size.height-54)};
  if(testing)frame={0,0,1440,900};
  window=[[NSWindow alloc] initWithContentRect:frame styleMask:NSWindowStyleMaskTitled|
    NSWindowStyleMaskFullSizeContentView|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable
    backing:NSBackingStoreBuffered defer:NO];
  window.releasedWhenClosed=NO;window.title=@"Lichtwerk Atelier 2";window.titleVisibility=NSWindowTitleHidden;
  window.titlebarAppearsTransparent=YES;window.backgroundColor=atelier::color(atelier::panel);
  window.contentMinSize={1080,708};
  window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
  v=[[AtelierView alloc] initWithFrame:frame];
  window.contentView=v;window.delegate=v;window.acceptsMouseMovedEvents=YES;
  [window makeFirstResponder:v];[window center];
  if(!testing){[window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];}
  S last=args.lastObject;
  if(!testing)[v openProject:v->project];
  if(initial)[v files:initial];
  else if(args.count>1 && [last hasPrefix:@"/"]){
    NSMutableArray *paths=[NSMutableArray array];
    for(int i=1;i<args.count;i++)
      if([args[i] hasPrefix:@"/"] && ![args[i-1] isEqual:@"--photo-test"])[paths addObject:[NSURL fileURLWithPath:args[i]]];  // that one is the output folder
    [v files:paths];
  }
  if([args containsObject:@"--play-test"])[self playTest];
  else if(NSUInteger k=[args indexOfObject:@"--photo-test"];k!=NSNotFound && k+1<args.count)[self photoTest:args[k+1]];
  else if(testing)[self test];
}
// --test --photo-test outdir file: open a photo, use the RAW tab and a look, save views as PNGs.
-(void)photoTest:(S)dir {
  __block int stage=0,ticks=0;
  auto shot=^(S name){
    [self->v displayIfNeeded];
    auto rep=[self->v bitmapImageRepForCachingDisplayInRect:self->v.bounds];
    [self->v cacheDisplayInRect:self->v.bounds toBitmapImageRep:rep];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[dir stringByAppendingPathComponent:name] atomically:YES];
  };
  __block double t0=0;
  [NSTimer scheduledTimerWithTimeInterval:.05 repeats:YES block:^(NSTimer *t){
    auto a=self->v;
    if(++ticks>1200){printf("Zeitüberschreitung in Schritt %d\n",stage);exit(1);}
    bool idle=a->image && !a->rendering && !a->pending && !a->loading;
    if(!idle)return;
    switch(stage++){
      case 0:printf("Foto offen: %s, Tab %d, Vorschau %d × %d\n",a->rawPhoto?"ja":"nein",a->tab,a->source->w,a->source->h);
             shot(@"1-raw.png");a->edit.v[RawTemp]=-25;a->edit.v[RawTone]=60;t0=CACurrentMediaTime();[a refresh];break;
      case 1:printf("RAW-Regler neu entwickelt in %.0f ms\n",(CACurrentMediaTime()-t0)*1e3);shot(@"2-raw-kuehl.png");
             [a activate:Pick+(int)[[catalog valueForKey:@"name"] indexOfObject:@"Goldene Stunde"]];t0=CACurrentMediaTime();break;
      case 2:printf("Look gewechselt in %.0f ms\n",(CACurrentMediaTime()-t0)*1e3);[a activate:TabLooks];shot(@"3-look.png");
             if([NSProcessInfo.processInfo.arguments containsObject:@"--verify-photo-export"]){
               auto file=[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"Foto-Test.jpg"]];
               atomic_bool cancel=false;
               auto result=runJobs({Job{a->url,a->edit,false,1}},file,false,cancel,[](int,S,double,double){});
               if(result.saved!=1){NSLog(@"Foto-Export fehlgeschlagen %@",result.errors);exit(2);}
               auto output=Photo::open(file);
               if(!output||!a->rawPhoto||output->w!=a->rawPhoto->w||output->h!=a->rawPhoto->h)exit(3);
               printf("Foto exportiert und wieder geöffnet: %d × %d\n",output->w,output->h);
             }
             [a activate:Split];[a activate:Play];break;
      case 3:printf("Play bei Foto: running=%d\n",a->running);shot(@"4-teilen.png");[a activate:TabRaw];[a activate:Reset];break;
      case 4:printf("Zurücksetzen behält RAW: %s\n",a->edit.v[RawTemp]==-25?"ja":"nein");shot(@"5-raw-nach-reset.png");exit(0);
    }
  }];
}
// --test --play-test clip: play once with Goldene Stunde in the real window,
// change halation at 2 s and switch to split view at 3 s, then report timing.
-(void)playTest {
  window.ignoresMouseEvents=YES;
  window.level=NSFloatingWindowLevel;  // occluded windows receive no presentation callbacks
  [window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
  __block int stage=0;
  double started=CACurrentMediaTime();
  __block double pressed=0;
  __block shared_ptr<Player> seen;
  [NSTimer scheduledTimerWithTimeInterval:.02 repeats:YES block:^(NSTimer *t){
    auto a=self->v;
    if(CACurrentMediaTime()-started>20+(a->movie?a->movie->duration:0)){
      fprintf(stderr,"Playback timeout at stage %d, position %.3f, running=%d, rendering=%d\n",stage,a->pos,a->running,a->rendering);
      exit(1);
    }
    if(stage==0 && a->image && !a->rendering){
      a->mute=true;a->audio.muted=YES;
      a->edit.choose((int)[[catalog valueForKey:@"name"] indexOfObject:@"Goldene Stunde"]);
      [a refresh];stage=1;
    }else if(stage==1 && !a->rendering){
      assert(!a->railView.hasHorizontalScroller && a->image->hdrAfter);
      [a displayIfNeeded];
      if(edrAvailable(a)){
        assert(!a->stillScreen.screen.hidden && a->stillScreen.look.contents);
        if(@available(macOS 15.0,*))assert(CGImageGetContentHeadroom((__bridge CGImageRef)a->image->hdrAfter)==4);
      }
      double height=a->canvas.size.height;
      [a activate:ToggleLooks];[a displayIfNeeded];
      assert(a->railView.hidden&&a->canvas.size.height>height);
      [a activate:ToggleLooks];[a displayIfNeeded];
      assert(!a->railView.hidden);
      pressed=CACurrentMediaTime();[a activate:Play];
      [a displayIfNeeded];
      if(a->player && a->player->edr && !a->player->hasPresented)
        assert(!a->stillScreen.screen.hidden && !a->player->video.opaque);
      stage=2;}
    else if(stage==2){
      if(a->player)seen=a->player;
      if(a->pos>2 && a->edit.v[Glow]!=80){a->edit.v[Glow]=80;[a refresh];}
      if(a->pos>3 && a->compare!=1)[a activate:Split];
      if(!a->running && seen){
        std::lock_guard<std::mutex> g(seen->lock);
        auto &p=seen->presented;
        if(p.empty() || !seen->hasPresented || seen->edr!=edrAvailable(a)){
          fprintf(stderr,"Playback failed: rendered=%d presented=%zu failed=%d EDR=%d display=%d visible=%d\n",
                  seen->rendered,p.size(),int(seen->failed.load()),seen->edr,edrAvailable(a),int(a.window.occlusionState&NSWindowOcclusionStateVisible));
          exit(1);
        }
        printf("EDR %d · erstes Bild %.1f ms\n",seen->edr,1000*(p.front()-pressed));
        double fps=a->movie->fps,worst=0;int gaps=0;
        for(size_t i=1;i<p.size();i++){double d=p[i]-p[i-1];worst=max(worst,d);gaps+=d>1.5/fps;}
        printf("Bilder im Clip %d · gerendert %d · angezeigt %zu · verspätet verworfen %d · Abstände > 1,5 Bilder %d · größter Abstand %.1f ms (Soll %.1f ms) · %d × %d\n",
          int(round(a->movie->duration*fps)),seen->rendered,p.size(),seen->late,gaps,worst*1000,1000/fps,
          int(seen->video.drawableSize.width),int(seen->video.drawableSize.height));
        for(double x:seen->lateAt)printf("%.2f ",x);
        printf("| Fenster sichtbar: %s ",(a.window.occlusionState&NSWindowOcclusionStateVisible)?"ja":"nein");
        printf("| pro 0,5 s angezeigt: ");
        for(int k=0;k<12;k++){int n=0;for(double x:p)n+=x-p[0]>=k*.5&&x-p[0]<k*.5+.5;printf("%d ",n);}
        printf("| Lücken bei ");
        for(size_t i=1;i<p.size();i++)if(p[i]-p[i-1]>1.5/fps)printf("%.2fs(%.0fms) ",p[i]-p[0],(p[i]-p[i-1])*1000);
        printf("\n");
        exit(0);
      }
      if(!a->running && !seen){NSLog(@"GPU-Wiedergabe nicht gestartet");exit(1);}
    }
  }];
}
#include "InteractionTest.inc"
-(void)test {
  __block int stage=0,ticks=0;
  auto shot=^(S name){
    [self->v displayIfNeeded];
    auto rep=[self->v bitmapImageRepForCachingDisplayInRect:self->v.bounds];
    [self->v cacheDisplayInRect:self->v.bounds toBitmapImageRep:rep];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:name atomically:YES];
  };
  [NSTimer scheduledTimerWithTimeInterval:.1 repeats:YES block:^(NSTimer *t){
    auto a=self->v;
    if(++ticks>450){NSLog(@"Timeout %d",stage);exit(1);}
    if(!a->image || !a->tiles[17] || (stage!=4 && (a->rendering || a->pending)))return;
    if(stage==0){
      for(double y:{19.,29.,40.}) {
        auto top=a.window.contentView.superview;
        auto at=[top hitTest:[a convertPoint:{248,y} toView:top.superview]];
        NSLog(@"Toolbar %.0f %@",y,at.className);
      }
      if([a->url.lastPathComponent hasPrefix:@"VID20261212134349"])assert(a->edit.mode==0);
      [a activate:Split];a->pos=min(37.,a->movie->duration*.8);[a refresh];stage++;
    }else if(stage==1 && a->strip[11] && a->posters.count>=min((NSUInteger)6,a->clips.count)){
      shot(@"Atelier-1.3.png");[self testControls];
      [a displayIfNeeded];[a->railView advance:519];shot(@"obj/at12-scroll.png");
      assert(!a->railView.hasHorizontalScroller && abs(a->railView.contentView.bounds.origin.x-519)<1);
      [a->railView advance:-100000];[a activate:LookView];[a activate:Pick+1];[a activate:Undo];
      assert(a->edit.look==0);[a activate:Redo];assert(a->edit.look==1);
      [a activate:TabColor];stage++;
    }else if(stage==2){
      shot(@"Atelier-1.3-Farbe.png");
      [a activate:TabFilm];shot(@"Atelier-1.3-Schein.png");
      auto point=[a convertPoint:{NSMidX(a->viewer)+.15*a->viewer.size.width,NSMidY(a->viewer)} toView:nil];
      [a rightMouseDown:[NSEvent mouseEventWithType:NSEventTypeRightMouseDown location:point modifierFlags:0 timestamp:.01 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1]];
      assert(a->customSpot && abs(a->spot.x-.65)<.002 && abs(a->spot.y-.5)<.002);
      [a activate:AutoSpot];assert(!a->customSpot);
      [a activate:TabColor];[a activate:TabLooks];[a activate:Film];[a activate:Pick+8];
      stage++;
    }else if(stage==3){
      a->mute=true;a->audio.muted=YES;
      [a activate:TabTexture];shot(@"Atelier-1.3-Textur.png");[a activate:Play];stage++;ticks=0;
    }else if(stage==4 && ticks>6){
      [a activate:Play];assert(!a->running);stage++;
    }else if(stage==5){
      [a activate:TabLooks];shot(@"obj/atelier-probe.png");
      for(int tab:{TabLooks,TabColor,TabFilm,TabTexture}){
        [a activate:tab];shot(@"obj/atelier-probe.png");
        auto targets=a->hits;
        for(auto hit:targets){
          if(hit.action<Slide||hit.action>HighNode)continue;
          auto loc=[a convertPoint:{NSMinX(hit.r)+hit.r.size.width*.81,NSMidY(hit.r)} toView:nil];
          auto send=[&](NSEventType type,int count){
            return [NSEvent mouseEventWithType:type location:loc modifierFlags:0 timestamp:count*.05 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:count pressure:1];};
          [a mouseDown:send(NSEventTypeLeftMouseDown,1)];[a mouseUp:send(NSEventTypeLeftMouseUp,1)];
          Edit defaults;defaults.choose(a->edit.look);
          int k=parameter(hit.action);
          assert(k>=0 && a->edit.v[k]!=defaults.v[k]);
          [a mouseDown:send(NSEventTypeLeftMouseDown,2)];[a mouseDragged:send(NSEventTypeLeftMouseDragged,2)];
          [a mouseUp:send(NSEventTypeLeftMouseUp,2)];
          Edit d;d.choose(a->edit.look);
          for(int k=0;k<Dials;k++)assert(a->edit.v[k]==d.v[k]);
        }
      }
      Edit check;double position=0;
      a->edit.v[Scatter]=64;
      assert(restore(serialize(a->edit,3.2),check,position) && position==3.2 && check.v[Scatter]==64);
      a->hover=Slide+Scatter;
      auto flags=[&](NSEventModifierFlags f){
        return [NSEvent keyEventWithType:NSEventTypeFlagsChanged location:NSZeroPoint modifierFlags:f timestamp:1 windowNumber:a.window.windowNumber context:nil characters:@"" charactersIgnoringModifiers:@"" isARepeat:NO keyCode:58];
      };
      [a flagsChanged:flags(NSEventModifierFlagOption)];
      assert(a->bypass==Slide+Scatter);
      Edit audition=a->edit;
      bypassTool(audition,a->bypass);assert(audition.v[Scatter]==0);
      [a flagsChanged:flags(0)];assert(!a->bypass && a->edit.v[Scatter]==64);
      a->hover=0;
      [a activate:CopyLook];
      NSLog(@"Lupe, Doppelklick, ⌥ und Laden OK");
      if(a->clips.count>1){
        int next=int(a->clips.count)-1;
        for(NSURL *u in a->clips)if([u.lastPathComponent hasPrefix:@"VID_"]){next=(int)[a->clips indexOfObject:u];break;}
        [a activate:1000+next];stage++;
      }
      else exit(0);
    }else if(stage==6 && !a->loading && a->posters.count==a->clips.count){
      NSLog(@"Atelier OK %.3f s, %@ %@",a->pos,a->url.lastPathComponent,profile(a->edit.mode));
      if([a->url.lastPathComponent hasPrefix:@"VID_"])assert(a->edit.mode==2);
      NSLog(@"%ld von %ld Clip-Vorschauen geladen",a->posters.count,a->clips.count);
      int original=a->edit.mode;
      [a activate:PasteLook];assert(a->edit.mode==original && a->edit.v[Scatter]==64);
      [a activate:Undo];assert(a->edit.mode==original && a->edit.v[Scatter]==0);
      // ⇧-click marks a clip for export, a second ⇧-click unmarks it.
      auto shiftClick=[&](int idx){
        [a displayIfNeeded];
        for(auto &h:a->hits)if(h.action==1000+idx){
          NSPoint p={NSMidX(h.r),a.bounds.size.height-NSMidY(h.r)};
          [a mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:p modifierFlags:NSEventModifierFlagShift
            timestamp:0 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1]];
          [a mouseUp:[NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:p modifierFlags:NSEventModifierFlagShift
            timestamp:0 windowNumber:a.window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:0]];
          return;
        }
        assert(!"clip row not drawn");
      };
      NSURL *active=a->url;
      shiftClick(0);assert(a->marked.count==1 && [a->marked containsObject:a->clips[0].path] && [a->url isEqual:active]);
      shiftClick(0);assert(a->marked.count==0);
      shiftClick(0);
      NSLog(@"Clip-Auswahl mit ⇧ OK");
      [a activate:TabLooks];shot(@"obj/atelier-normal.png");
      [a.window setContentSize:{1080,708}];[a activate:TabFilm];shot(@"obj/atelier-small.png");
      [a->railView advance:250];
      auto simulate=[&](int phase,int dx,int momentum=0){
        auto wheel=CGEventCreateScrollWheelEvent(nullptr,kCGScrollEventUnitPixel,2,0,dx);
        CGEventSetIntegerValueField(wheel,kCGScrollWheelEventIsContinuous,1);
        CGEventSetIntegerValueField(wheel,kCGScrollWheelEventScrollPhase,phase);
        CGEventSetIntegerValueField(wheel,kCGScrollWheelEventMomentumPhase,momentum);
        auto event=[NSEvent eventWithCGEvent:wheel];
        NSLog(@"Geste %lu, dx %.1f",event.phase,event.scrollingDeltaX);
        [a->railView scrollWheel:event];
        CFRelease(wheel);
      };
      simulate(1,-8);simulate(2,-40);simulate(4,0);simulate(0,-12,1);simulate(0,-4,2);simulate(0,0,3);stage++;ticks=0;
    }else if(stage==7 && ticks>=5){
      NSLog(@"Trackpad horizontal 250 → %.1f",a->railView.contentView.bounds.origin.x);
      int code=abs(a->railView.contentView.bounds.origin.x-314)<1?0:3;
      // Context menu, selection circle and removing clips from the project.
      NSMenu *m=[a clipMenu:0];
      assert([m indexOfItemWithTitle:@"Auswahl aufheben"]>=0 && [m indexOfItemWithTitle:@"Aus Projekt entfernen"]>=0);
      [a activate:3001];assert(a->marked.count==2);
      m=[a clipMenu:1];assert([m indexOfItemWithTitle:@"2 Clips aus Projekt entfernen"]>=0);
      a->hover=1002;shot(@"obj/atelier-projekt.png");
      // Project folder: JSON, links to the originals, rename, adding to another project.
      auto fm=NSFileManager.defaultManager;
      auto linksIn=^NSArray *(S name){return [fm contentsOfDirectoryAtPath:[[a projectFolder:name] URLByAppendingPathComponent:@"Clips"].path error:nil];};
      NSDictionary *doc=[a readProject:@"Test"];
      assert([(NSArray *)doc[@"clips"] count]==3 && [(NSArray *)doc[@"selected"] count]==2 && linksIn(@"Test").count==3);
      S first=linksIn(@"Test").firstObject;
      assert([[a->clips valueForKey:@"path"] containsObject:[fm destinationOfSymbolicLinkAtPath:[[[a projectFolder:@"Test"] URLByAppendingPathComponent:@"Clips"] URLByAppendingPathComponent:first].path error:nil]]);
      assert([a moveProject:@"Test B"] && [[a projectNames] isEqual:@[@"Test B"]] && [a readProject:@"Test B"]);
      [a addClips:@[a->clips[0]] toProject:@"Andere"];
      assert([(NSArray *)[a readProject:@"Andere"][@"clips"] count]==1 && linksIn(@"Andere").count==1);
      NSURL *active=a->url;NSUInteger n=a->clips.count;
      assert(![[a markedClips] containsObject:active]);
      [a removeClips:[a markedClips]];assert(a->clips.count==n-2 && !a->marked.count && [a->url isEqual:active]);
      [a removeClips:a->clips];assert(!a->clips.count && !a->image && !a->url);
      [a displayIfNeeded];shot(@"obj/atelier-leer.png");
      assert(![(NSArray *)[a readProject:@"Test B"][@"clips"] count] && !linksIn(@"Test B").count);
      [a files:@[[a projectFolder:@"Andere"]]];  // like dropping the project folder from the Finder
      assert([a->project isEqual:@"Andere"] && a->clips.count==1);
      [fm removeItemAtURL:[a projectFolder:@"Andere"].URLByDeletingLastPathComponent error:nil];
      NSLog(@"Projektordner, Verweise, Umbenennen und Öffnen aus dem Finder OK");
      NSLog(@"Projekt: Kontextmenü, Auswahl und Entfernen OK");
      exit(code);
    }
  }];
}
@end
#include "BatchTest.inc"
#include "FrameTest.inc"
#include "Benchmark.inc"
int main(int argc,char **argv){
  @autoreleasepool {
    if(argc>1 && !strcmp(argv[1],"--bench"))return bench(NSProcessInfo.processInfo.arguments);
    if(argc>1 && !strcmp(argv[1],"--gpu-check"))return atelier::gpuCheck(NSProcessInfo.processInfo.arguments);
    if(argc>1 && !strcmp(argv[1],"--still"))return frameTest(NSProcessInfo.processInfo.arguments);
    if(argc>1 && !strcmp(argv[1],"--test-batch"))return testBatch(NSProcessInfo.processInfo.arguments);
    if(argc>1 && (!strcmp(argv[1],"--proof") || !strcmp(argv[1],"--effects") || !strcmp(argv[1],"--render")))
      return atelier::proof(NSProcessInfo.processInfo.arguments);
    if([NSProcessInfo.processInfo.arguments containsObject:@"--test"])[NSUserDefaults.standardUserDefaults registerDefaults:@{@"NSQuitAlwaysKeepsWindows":@NO}];
    [NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    Atelier *delegate=[Atelier new];NSApp.delegate=delegate;[NSApp run];(void)delegate;
  }
}
