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
struct Player {
  struct View { Edit edit; int compare=0; bool peek=false,grey=false; float split=.5f,line=0; };
  PlayerScreen *screen=nil;
  CALayer *clip=nil;
  CAMetalLayer *video=nil;
  std::mutex lock;
  View want;
  atomic_bool changed{false};
  atomic_bool stop{false},failed{false},ready{false};
  atomic<double> origin{0};  // clip time t is due at origin + t (CACurrentMediaTime)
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
  static shared_ptr<Player> start(NSView *host,NSURL *url,const View &v,double from,double origin,double vsync){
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
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);  // as LW::display
    p->video.colorspace=space;CGColorSpaceRelease(space);
    p->video.contentsGravity=kCAGravityResize;
    p->video.minificationFilter=kCAFilterTrilinear;
    p->video.magnificationFilter=kCAFilterNearest;  // 1:1 and larger: show pixels, never smear grain
    [p->clip addSublayer:p->video];
    p->screen=[[PlayerScreen alloc] initWithFrame:NSZeroRect];
    p->screen.layer=p->clip;p->screen.wantsLayer=YES;  // layer-hosting
    [host addSubview:p->screen positioned:NSWindowBelow relativeTo:nil];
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
      look->shape(w,h);base->shape(w,h);  // allocate before the clock starts
      if(origin<0)origin=CACurrentMediaTime()+.08-from;
      ready=true;
      id<MTLCommandBuffer> last=nil;
      while(!stop)@autoreleasepool{
        CMSampleBufferRef s=[m.out copyNextSampleBuffer];
        if(!s)break;
        double t=CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(s))-m.start,due=origin+t;
        if(due<CACurrentMediaTime()-.25/m.fps){late++;lateAt.push_back(t);CFRelease(s);continue;}
        if(changed){
          std::lock_guard<std::mutex> g(lock);now=want;changed=false;
          if(!Develop::supports(now.edit)){failed=true;CFRelease(s);break;}
          look->apply(now.edit);base->apply(neutral(now.edit.mode));
        }
        // Stay at most two frames ahead: Core Animation skips drawables queued much earlier.
        double wait=due-2/m.fps-CACurrentMediaTime();
        if(wait>0)std::this_thread::sleep_for(std::chrono::duration<double>(wait));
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
        if(plain||now.compare==1)base->frame(in,nullptr,time,d.texture,cb);
        if(!plain)look->frame(in,nullptr,time,d.texture,cb);
        [cb addCompletedHandler:^(id<MTLCommandBuffer>){CFRelease(s);}];
        CFRetain(s);
        [d addPresentedHandler:^(id<MTLDrawable> drawable){
          std::lock_guard<std::mutex> g(lock);
          if(drawable.presentedTime>0){
            presented.push_back(drawable.presentedTime);
            if(shown)CFRelease(shown);
            shown=s;
          }else CFRelease(s);
        }];
        // Aim at the refresh nearest to the frame time, not the first one after it.
        [cb presentDrawable:d atTime:due-vsync/2];
        [cb commit];
        last=cb;rendered++;
      }
      [last waitUntilCompleted];
      [m.reader cancelReading];
    }
    dispatch_semaphore_signal(finished);
  }
};
}
