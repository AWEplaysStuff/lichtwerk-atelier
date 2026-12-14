#pragma once
// Full-resolution playback on the GPU: the export's pixels (Develop.h), shown
// in a Metal layer at each frame's own time. A frame is skipped only when it is
// already late, so picture and sound stay together.
#include "Develop.h"
#include <mutex>
#import <QuartzCore/CAMetalLayer.h>
// Hosts the video above the viewer's drawing; clicks go to the view below.
@interface PlayerScreen : NSView
@end
@implementation PlayerScreen
-(NSView *)hitTest:(NSPoint)p{return nil;}
-(BOOL)isFlipped{return YES;}
@end
namespace atelier {
inline void enableEDR(CALayer *layer){
  if(@available(macOS 26.0,*)){
    layer.contentsHeadroom=4;
    layer.preferredDynamicRange=CADynamicRangeHigh;
  }else if(@available(macOS 14.0,*))layer.wantsExtendedDynamicRangeContent=YES;
}
inline bool edrAvailable(NSView *host){
  if(@available(macOS 14.0,*))return host.window.screen.maximumPotentialExtendedDynamicRangeColorComponentValue>1;
  return false;
}
struct StillScreen {
  PlayerScreen *screen=nil;
  CALayer *look=nil,*mask=nil,*neutral=nil;
  void attach(NSView *host){
    screen=[[PlayerScreen alloc] initWithFrame:NSZeroRect];
    CALayer *clip=[CALayer layer];
    clip.masksToBounds=YES;clip.cornerRadius=5;clip.geometryFlipped=YES;
    look=[CALayer layer];mask=[CALayer layer];neutral=[CALayer layer];
    mask.masksToBounds=YES;
    [clip addSublayer:look];[clip addSublayer:mask];[mask addSublayer:neutral];
    for(CALayer *layer in @[look,neutral]){
      layer.contentsFormat=kCAContentsFormatRGBA16Float;
      enableEDR(layer);
      layer.minificationFilter=kCAFilterTrilinear;
      layer.magnificationFilter=kCAFilterNearest;
    }
    screen.layer=clip;screen.wantsLayer=YES;screen.hidden=YES;
    [host addSubview:screen positioned:NSWindowBelow relativeTo:nil];
  }
  void show(NSRect viewer,NSRect picture,id image,id before,float split){
    [CATransaction begin];[CATransaction setDisableActions:YES];
    screen.hidden=!image;
    screen.frame=viewer;
    look.frame=neutral.frame={{picture.origin.x-viewer.origin.x,picture.origin.y-viewer.origin.y},picture.size};
    mask.frame={{0,0},{viewer.size.width*split,viewer.size.height}};
    look.contents=image;neutral.contents=before;
    [CATransaction commit];
  }
};
struct Player : std::enable_shared_from_this<Player> {
  struct View { Edit edit; int compare=0; bool peek=false,grey=false; float split=.5f,line=0; };
  PlayerScreen *screen=nil;
  CALayer *clip=nil;
  CAMetalLayer *video=nil;
  std::mutex lock;
  View want;
  atomic_bool changed{false};
  atomic_bool stop{false},failed{false},ready{false};
  atomic<double> origin{0};  // clip time t is due at origin + t (CACurrentMediaTime)
  atomic_bool hasPresented{false};
  bool edr=false;
  double vsync=1/60.;
  dispatch_semaphore_t finished=dispatch_semaphore_create(0);
  // Measurements for --play-test
  int rendered=0,late=0;
  vector<double> lateAt;  // clip times of skipped frames
  vector<double> presented;
  static Edit neutral(int mode){return plain(mode);}
  void set(const View &v){std::lock_guard<std::mutex> g(lock);want=v;changed=true;}
  CMSampleBufferRef shown=nullptr;  // the newest presented frame, kept for the still
  ~Player(){if(shown)CFRelease(shown);}
  // Stops decoding; the last frame stays on screen until hide().
  void end(){
    stop=true;
    dispatch_semaphore_wait(finished,DISPATCH_TIME_FOREVER);
  }
  void hide(){[screen removeFromSuperview];}
  // The frame on screen now (retained), or null.
  CMSampleBufferRef last(){
    std::lock_guard<std::mutex> g(lock);
    return shown?(CMSampleBufferRef)CFRetain(shown):nullptr;
  }
  // origin < 0: the player sets the clock once its first frame can be on time.
  static shared_ptr<Player> start(NSView *host,NSView *still,NSURL *url,const View &v,double from,double origin,double vsync){
    auto dev=MTLCreateSystemDefaultDevice();
    if(!dev||!Develop::supports(v.edit))return nullptr;
    auto p=make_shared<Player>();
    p->want=v;p->origin=origin;p->vsync=vsync;
    p->clip=[CALayer layer];
    p->clip.masksToBounds=YES;p->clip.cornerRadius=5;p->clip.geometryFlipped=YES;
    p->video=[CAMetalLayer layer];
    p->video.device=dev;
    p->video.pixelFormat=MTLPixelFormatRGBA16Float;
    p->video.framebufferOnly=NO;
    p->edr=edrAvailable(host);
    p->video.opaque=NO;
    if(p->edr){
      p->video.wantsExtendedDynamicRangeContent=YES;
      if(@available(macOS 26.0,*))p->video.contentsHeadroom=4;
    }
    auto space=CGColorSpaceCreateWithName(p->edr?kCGColorSpaceExtendedLinearSRGB:kCGColorSpaceSRGB);
    p->video.colorspace=space;CGColorSpaceRelease(space);
    p->video.contentsGravity=kCAGravityResize;
    p->video.minificationFilter=kCAFilterTrilinear;
    p->video.magnificationFilter=kCAFilterNearest;  // 1:1 and larger: show pixels, never smear grain
    [p->clip addSublayer:p->video];
    p->screen=[[PlayerScreen alloc] initWithFrame:NSZeroRect];
    p->screen.layer=p->clip;p->screen.wantsLayer=YES;  // layer-hosting
    [host addSubview:p->screen positioned:NSWindowAbove relativeTo:still];
    std::thread([p,url,from]{p->run(url,from);}).detach();
    return p;
  }
  // Both rectangles in the host view's coordinates.
  void place(NSRect viewer,NSRect picture){
    [CATransaction begin];[CATransaction setDisableActions:YES];
    screen.frame=viewer;
    video.frame={{picture.origin.x-viewer.origin.x,picture.origin.y-viewer.origin.y},picture.size};
    [CATransaction commit];
  }
  void run(NSURL *url,double from){
    @autoreleasepool{
      LW::Movie m;
      View now;
      {std::lock_guard<std::mutex> g(lock);now=want;changed=false;}
      shared_ptr<Develop> look,base;
      if(m.open(url)&&m.seek(from)){
        look=Develop::open(now.edit,m,video.device);
        base=Develop::open(neutral(now.edit.mode),m,video.device);
      }
      auto size=m.track.naturalSize;
      bool swap=fabs(m.track.preferredTransform.b)>.5;
      int w=int(swap?size.height:size.width),h=int(swap?size.width:size.height);
      if(!look||!base){failed=true;dispatch_semaphore_signal(finished);return;}
      video.drawableSize={double(w),double(h)};
      look->P.hdrOutput=base->P.hdrOutput=edr?1:0;
      bool starting=origin<0;
      auto owner=shared_from_this();
      id<MTLCommandBuffer> last=nil;
      while(!stop)@autoreleasepool{
        CMSampleBufferRef s=[m.out copyNextSampleBuffer];
        if(!s)break;
        double t=CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(s))-m.start,due=origin+t;
        if(!starting && due<CACurrentMediaTime()-.25/m.fps){late++;lateAt.push_back(t);CFRelease(s);continue;}
        if(changed){
          std::lock_guard<std::mutex> g(lock);now=want;changed=false;
          if(!Develop::supports(now.edit)){failed=true;CFRelease(s);break;}
          look->apply(now.edit);base->apply(neutral(now.edit.mode));
        }
        // Stay at most two frames ahead: Core Animation skips drawables queued much earlier.
        double wait=due-2/m.fps-CACurrentMediaTime();
        if(!starting && wait>0)std::this_thread::sleep_for(std::chrono::duration<double>(wait));
        id<CAMetalDrawable> d=[video nextDrawable];
        auto in=CMSampleBufferGetImageBuffer(s);
        if(!d||!in){CFRelease(s);continue;}
        id<MTLCommandBuffer> cb=[look->queue commandBuffer];
        int time=int(round(t*m.fps));
        bool plain=now.compare==2||now.peek;
        base->P.grey=look->P.grey=now.grey;
        base->P.fromX=0;base->P.line=0;
        look->P.fromX=now.compare==1&&!plain?int(round(now.split*w)):0;
        look->P.line=now.compare==1&&!plain?now.line:0;
        if(!cb || ((plain||now.compare==1)&&!base->frame(in,nullptr,time,d.texture,cb)) ||
           (!plain&&!look->frame(in,nullptr,time,d.texture,cb))){
          CFRelease(s);failed=true;break;
        }
        [cb addCompletedHandler:^(id<MTLCommandBuffer>){CFRelease(s);}];
        CFRetain(s);
        [d addPresentedHandler:^(id<MTLDrawable> drawable){
          std::lock_guard<std::mutex> g(owner->lock);
          if(drawable.presentedTime>0){
            owner->presented.push_back(drawable.presentedTime);
            if(owner->shown)CFRelease(owner->shown);
            owner->shown=s;owner->hasPresented=true;
          }else CFRelease(s);
        }];
        // Start on the first decoded frame, without a fixed preroll.
        if(starting){
          due=CACurrentMediaTime()+vsync;
          origin=due-t;starting=false;
        }
        // Aim at the refresh nearest to the frame time, not the first one after it.
        [cb presentDrawable:d atTime:due-vsync/2];
        [cb commit];
        last=cb;rendered++;ready=true;
      }
      if(!ready && !stop)failed=true;
      [last waitUntilCompleted];
      [m.reader cancelReading];
    }
    dispatch_semaphore_signal(finished);
  }
};
}
