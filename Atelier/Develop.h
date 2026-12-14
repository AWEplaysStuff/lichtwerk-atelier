#pragma once
// Metal export and playback path for Edit::render + pack (Develop.metal).
#include "Color.h"
#import <Metal/Metal.h>
#import <CoreVideo/CVMetalTextureCache.h>
namespace atelier {
struct GPUParams {  // layout of Params in Develop.metal
  int w,h,swap,flipX,flipY,full,mode,time;
  float kr,kb,v[23];  // Dial values up to RawTemp
  int fit;
  float src[5],dst[5],r[3],b[3],saturation;
  int film,halo,crisp,dust,bloom;
  float thr,fr,fg,fb,edge,soft,grain,cell,mono,chroma,norm;
  uint32_t seed;
  float bloomStrength,shoulder;
  int grey,fromX;
  float line;
  int depth,gw,gh,step;
  float amount,relief,atmosphere;
  int hdrTransfer,hdrOutput;
};
using F4=float __attribute__((ext_vector_type(4)));
struct Develop {
  id<MTLDevice> dev;
  id<MTLCommandQueue> queue;
  CVMetalTextureCacheRef cache=nullptr;
  id<MTLBuffer> camera,look,tabs,img,light,turned,grid;
  GPUParams P{};
  int lookId=-1,modeId=-1;  // tables currently loaded
  id<MTLBuffer> stillIn,stillOut;
  const void *uploaded=nullptr;uint64_t uploadedKey=0;  // address + sampled pixels
  F4 kHalo,kBloom;
  ~Develop(){ if(cache)CFRelease(cache); }
  static NSDictionary<NSString*,id<MTLComputePipelineState>> *pipelines(id<MTLDevice> dev){
    static NSDictionary *all;
    static dispatch_once_t once;
    dispatch_once(&once,^{
      auto code=[NSString stringWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"Develop" ofType:@"metal"]
                                          encoding:NSUTF8StringEncoding error:nil];
      auto options=[MTLCompileOptions new];
      options.fastMathEnabled=NO;  // stay within rounding of the CPU path
      NSError *err=nil;
      id<MTLLibrary> lib=code?[dev newLibraryWithSource:code options:options error:&err]:nil;
      if(!lib){NSLog(@"Develop.metal: %@",err);return;}
      NSMutableDictionary *d=[NSMutableDictionary dictionary];
      for(NSString *name in @[@"grade",@"bloomSource",@"bloomApply",@"scene",@"blurRows",@"transpose",@"finish",@"show",@"blurGrid",@"gridMoments",@"gridHaze",@"localContrast",@"gradeRGB",@"frameOut"]){
        id<MTLComputePipelineState> p=[dev newComputePipelineStateWithFunction:[lib newFunctionWithName:name] error:&err];
        if(!p){NSLog(@"%@: %@",name,err);return;}
        d[name]=p;
      }
      all=d;
    });
    return all;
  }
  static int segments(int n,int L){return (n+L-1)/L;}
  static float decay(float r){return expf(-1.f/fmaxf(.5f,r));}  // film::blur
  // Returns nil when this edit or clip needs the CPU path.
  static bool supports(const Edit &){return true;}
  static shared_ptr<Develop> open(const Edit &e,LW::Movie &m,id<MTLDevice> dev=MTLCreateSystemDefaultDevice()){
    auto pipes=dev?pipelines(dev):nil;
    auto size=m.track.naturalSize;
    int longest=int(max(size.width,size.height));
    if(!pipes || !supports(e) || segments(longest,8)>pipes[@"blurRows"].maxTotalThreadsPerThreadgroup)return nullptr;
    auto d=make_shared<Develop>();
    return d->setup(e,m,dev)?d:nullptr;
  }
  // For stills: no movie, the preview arrives as RGB.
  static shared_ptr<Develop> forStills(){
    auto dev=MTLCreateSystemDefaultDevice();
    if(!dev||!pipelines(dev))return nullptr;
    auto d=make_shared<Develop>();
    d->dev=dev;d->queue=[dev newCommandQueue];
    d->tabs=[dev newBufferWithLength:2*4097*sizeof(float) options:MTLResourceStorageModeShared];
    memcpy(d->tabs.contents,film::tables().sc,4097*sizeof(float));
    memcpy((float *)d->tabs.contents+4097,film::tables().di,4097*sizeof(float));
    return d;
  }
  // Edit::render on the GPU (same frame within one 16-bit step).
  Frame still(const Preview &p,const Edit &e){
    apply(e);
    if(p.w!=P.w||p.h!=P.h)shape(p.w,p.h);
    size_t bytes=p.pixels.size()*sizeof(C);
    static_assert(sizeof(C)==sizeof(F4));
    if(stillIn.length!=bytes){
      stillIn=[dev newBufferWithLength:bytes options:MTLResourceStorageModeShared];
      stillOut=[dev newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    }
    // The same preview is developed again on every edit: upload it once.
    uint64_t key=p.time;
    for(size_t i=0;i<p.pixels.size();i+=p.pixels.size()/257+1){C c=p.pixels[i];key=key*1099511628211u^*(uint64_t *)&c^*((uint32_t *)&c+2);}
    if(!stillIn||!stillOut||!img||!light||!turned||!grid||
       segments(max(p.w,p.h),8)>pipelines(dev)[@"blurRows"].maxTotalThreadsPerThreadgroup)return e.render(p);
    if(uploaded!=p.pixels.data()||uploadedKey!=key){
      memcpy(stillIn.contents,p.pixels.data(),bytes);uploaded=p.pixels.data();uploadedKey=key;
    }
    auto cb=frame(nullptr,nullptr,p.time,nil,nil,stillIn,stillOut);
    [cb waitUntilCompleted];
    if(!cb||cb.status!=MTLCommandBufferStatusCompleted)return e.render(p);
    Frame f(p.pixels.size());
    memcpy(f.data(),stillOut.contents,bytes);
    return f;
  }
  static Encode make(const Edit &e,LW::Movie &m,int hdrOutput=0){
    auto d=open(e,m);
    if(!d)return nullptr;
    d->P.hdrOutput=hdrOutput;
    return [d](CVPixelBufferRef in,CVPixelBufferRef out,int time){return d->frame(in,out,time);};
  }
  bool setup(const Edit &e,LW::Movie &m,id<MTLDevice> device){
    dev=device;queue=[dev newCommandQueue];
    if(CVMetalTextureCacheCreate(nullptr,nullptr,dev,nullptr,&cache)!=kCVReturnSuccess)return false;
    tabs=[dev newBufferWithLength:2*4097*sizeof(float) options:MTLResourceStorageModeShared];
    memcpy(tabs.contents,film::tables().sc,4097*sizeof(float));
    memcpy((float *)tabs.contents+4097,film::tables().di,4097*sizeof(float));
    auto t=m.track.preferredTransform;
    P.swap=fabs(t.b)>.5;
    P.flipX=P.swap?t.c<0:t.a<0;
    P.flipY=P.swap?t.b<0:t.d<0;
    P.full=m.full;P.hdrTransfer=m.hdrTransfer;
    apply(e);
    return true;
  }
  // Change the settings between frames (playback).
  void apply(const Edit &e){
    auto grid=[&](const float *p,int n,int stride){
      id<MTLBuffer> b=[dev newBufferWithLength:sizeof(F4)*n*n*n options:MTLResourceStorageModeShared];
      auto q=(F4 *)b.contents;
      for(int i=0;i<n*n*n;i++)q[i]=F4{p[stride*i],p[stride*i+1],p[stride*i+2],0};
      return b;
    };
    if(modeId!=min(e.mode,1))camera=grid(tables+3*65*65*65*(modeId=min(e.mode,1)),65,3);
    if(lookId!=e.look)look=grid((const float *)(grids.data()+volume*(lookId=e.look)),N,sizeof(C)/sizeof(float));
    P.mode=e.mode;
    for(int i=0;i<RawTemp;i++)P.v[i]=e.v[i];  // RAW dials act before the GPU
    if((P.fit=e.fit.active)){
      auto &f=e.fit;
      for(int k=0;k<5;k++)P.src[k]=f.src.q[k],P.dst[k]=f.dst.q[k];
      for(int j=0;j<3;j++)P.r[j]=f.dst.a[j]-f.src.a[j],P.b[j]=f.dst.b[j]-f.src.b[j];
      P.saturation=clamp((f.dst.s+.022f)/(f.src.s+.022f),.1f,1.85f);
    }
    if(P.w){derive();scratch();}
  }
  // Size-dependent settings, as Edit::render derives them from the frame.
  void shape(int w,int h){
    P.w=w;P.h=h;
    derive();
    img=[dev newBufferWithLength:sizeof(F4)*w*h options:MTLResourceStorageModePrivate];
    scratch();
  }
  // The neutral side of A/B and grain-only looks need no full-size blur surfaces.
  void scratch(){
    size_t count=size_t(P.w)*P.h;
    size_t bytes=(P.halo||P.crisp||P.bloom)?8*count:16;
    if(light.length!=bytes || turned.length!=bytes){
      light=[dev newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
      turned=[dev newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
    }
    size_t cells=P.depth?size_t(P.gw)*P.gh:1;
    if(grid.length!=sizeof(F4)*cells)
      grid=[dev newBufferWithLength:sizeof(F4)*cells options:MTLResourceStorageModePrivate];
  }
  void derive(){
    int h=P.h;
    auto fp=e().filmSettings();
    float sc=h/1080.f;
    P.halo=fp.glow>0;P.crisp=fp.soft>0||fp.edge>0;P.dust=fp.dust>0;
    P.film=P.halo||P.crisp||P.dust;
    P.thr=film::toScene(fp.cut);P.fr=1.1f*fp.glow;
    P.fg=(.12f+.5f*fp.hue)*fp.chroma+(1-fp.chroma)*1.f;P.fb=(1-fp.chroma)*1.f;
    P.edge=fp.edge;P.soft=fp.soft;P.grain=fp.dust;
    P.cell=fmaxf(fp.size*sc,.5f);P.mono=1-fp.color;P.chroma=fp.color;
    P.norm=1/sqrtf(P.mono*P.mono+P.chroma*P.chroma+1e-6f);
    float r=fmaxf(fp.radius*sc,.5f);
    kHalo=F4{decay(r),decay(3.2f*r),decay(.8f*r),decay(1.2f*sc)};
    P.bloom=P.v[Scatter]>0;P.bloomStrength=P.v[Scatter]*.01f;
    float scale=P.v[ScatterRadius]/18.f;
    kBloom=F4{decay(h*.012f*scale),decay(h*.05f*scale),.5f,.5f};
    P.shoulder=P.v[Shoulder]*.01f;
    // develop::light with stocks[0], as Edit::render calls it
    P.depth=P.v[Depth]>0;P.amount=P.v[Depth]*.01f;
    P.relief=develop::stocks[0].relief;P.atmosphere=develop::stocks[0].atmosphere;
    P.step=max(1,h/180);P.gw=(P.w+P.step-1)/P.step;P.gh=(h+P.step-1)/P.step;
  }
  Edit e() const { Edit x;for(int i=0;i<RawTemp;i++)x.v[i]=P.v[i];return x; }
  id<MTLTexture> plane(CVPixelBufferRef b,int i,MTLPixelFormat format,vector<CVMetalTextureRef> &keep){
    CVMetalTextureRef t=nullptr;
    if(CVMetalTextureCacheCreateTextureFromImage(nullptr,cache,b,nullptr,format,CVPixelBufferGetWidthOfPlane(b,i),
         CVPixelBufferGetHeightOfPlane(b,i),i,&t)!=kCVReturnSuccess)return nil;
    keep.push_back(t);
    return CVMetalTextureGetTexture(t);
  }
  // Export: out is the encoder buffer; the work is committed. Playback: view is
  // the drawable texture of the output size and cb is the caller's, not committed.
  // Stills: rgb holds the oriented preview (P.w x P.h), result receives the frame.
  id<MTLCommandBuffer> frame(CVPixelBufferRef in,CVPixelBufferRef out,int time,id<MTLTexture> view=nil,id<MTLCommandBuffer> into=nil,
                             id<MTLBuffer> rgb=nil,id<MTLBuffer> result=nil){
    auto keep=make_shared<vector<CVMetalTextureRef>>();
    auto release=[keep]{for(auto t:*keep)CFRelease(t);};
    id<MTLTexture> Y=nil,UV=nil,oY=view,oUV=view;
    int w=P.w,h=P.h;
    if(!rgb){
      if(CVPixelBufferGetPlaneCount(in)!=2)return nil;
      w=view?int(view.width):int(CVPixelBufferGetWidth(out));h=view?int(view.height):int(CVPixelBufferGetHeight(out));
      if(P.hdrOutput==3 && P.swap)std::swap(w,h);
      if(w!=P.w||h!=P.h)shape(w,h);
      if(!img||!light||!turned||!grid||!camera||!look||!tabs)return nil;
      auto matrix=CVBufferGetAttachment(in,kCVImageBufferYCbCrMatrixKey,nullptr);
      bool wide=matrix && CFEqual(matrix,kCVImageBufferYCbCrMatrix_ITU_R_2020);
      bool sd=matrix && CFEqual(matrix,kCVImageBufferYCbCrMatrix_ITU_R_601_4);
      P.kr=wide?.2627f:sd?.299f:.2126f;P.kb=wide?.0593f:sd?.114f:.0722f;
      Y=plane(in,0,MTLPixelFormatR16Uint,*keep),UV=plane(in,1,MTLPixelFormatRG16Uint,*keep);
      if(!view && !result)oY=plane(out,0,MTLPixelFormatR16Uint,*keep),oUV=plane(out,1,MTLPixelFormatRG16Uint,*keep);
      if(!Y||!UV||(!result&&(!oY||!oUV))){release();return nil;}
    }
    P.time=time;P.seed=unsigned(time)*3u+1u;
    auto pipes=pipelines(dev);
    id<MTLCommandBuffer> cb=into?:[queue commandBuffer];
    id<MTLComputeCommandEncoder> c=[cb computeCommandEncoder];
    [c setBytes:&P length:sizeof(P) atIndex:0];
    auto run=[&](NSString *name,int x,int y){
      [c setComputePipelineState:pipes[name]];
      [c dispatchThreads:MTLSizeMake(x,y,1) threadsPerThreadgroup:MTLSizeMake(16,16,1)];
    };
    // Columns first on the transposed copy, then rows (film::blur order differs, the result does not).
    auto blur=[&](id<MTLBuffer> b,F4 k){
      auto turn=[&](id<MTLBuffer> from,id<MTLBuffer> to,int x,int y){
        uint32_t size[2]={uint32_t(x),uint32_t(y)};
        [c setComputePipelineState:pipes[@"transpose"]];
        [c setBuffer:from offset:0 atIndex:0];[c setBuffer:to offset:0 atIndex:1];
        [c setBytes:size length:sizeof(size) atIndex:2];
        [c dispatchThreadgroups:MTLSizeMake((x+15)/16,(y+15)/16,1) threadsPerThreadgroup:MTLSizeMake(16,16,1)];
      };
      auto rows=[&](id<MTLBuffer> data,int n,int lines){
        uint32_t shape[4]={uint32_t(n),1,uint32_t(n),uint32_t(lines)};
        [c setComputePipelineState:pipes[@"blurRows"]];
        [c setBuffer:data offset:0 atIndex:0];
        [c setBytes:shape length:sizeof(shape) atIndex:1];
        [c setBytes:&k length:sizeof(k) atIndex:2];
        [c dispatchThreadgroups:MTLSizeMake(lines,1,1) threadsPerThreadgroup:MTLSizeMake(1,segments(n,8),1)];
      };
      turn(b,turned,w,h);
      rows(turned,h,w);
      turn(turned,b,h,w);
      rows(b,w,h);
      [c setBytes:&P length:sizeof(P) atIndex:0];
    };
    [c setTexture:Y atIndex:0];[c setTexture:UV atIndex:1];
    [c setBuffer:camera offset:0 atIndex:1];[c setBuffer:look offset:0 atIndex:2];[c setBuffer:img offset:0 atIndex:3];
    [c setBuffer:light offset:0 atIndex:4];[c setBuffer:tabs offset:0 atIndex:5];
    if(rgb){[c setBuffer:rgb offset:0 atIndex:6];run(@"gradeRGB",w,h);}
    else run(@"grade",w,h);
    [c setBuffer:img offset:0 atIndex:1];[c setBuffer:light offset:0 atIndex:2];[c setBuffer:tabs offset:0 atIndex:3];
    if(P.depth){
      [c setBuffer:img offset:0 atIndex:1];[c setBuffer:grid offset:0 atIndex:2];
      run(@"gridMoments",P.gw,P.gh);
      auto pass=[&](F4 k){
        [c setComputePipelineState:pipes[@"blurGrid"]];
        [c setBuffer:grid offset:0 atIndex:0];
        [c setBytes:&k length:sizeof(k) atIndex:2];
        for(int axis=0;axis<2;axis++){
          uint32_t n=axis?P.gh:P.gw,lines=axis?P.gw:P.gh;
          uint32_t shape[4]={n,uint32_t(axis?P.gw:1),uint32_t(axis?1:P.gw),lines};
          [c setBytes:shape length:sizeof(shape) atIndex:1];
          [c dispatchThreadgroups:MTLSizeMake(lines,1,1) threadsPerThreadgroup:MTLSizeMake(1,segments(n,8),1)];
        }
        [c setBytes:&P length:sizeof(P) atIndex:0];
        [c setBuffer:img offset:0 atIndex:1];[c setBuffer:grid offset:0 atIndex:2];
      };
      float H=P.gh;  // film::blur radii of develop::light; k = 0 leaves a channel as is
      pass(F4{decay(H*.005f),decay(H*.005f),decay(H*.0304f),0});
      pass(F4{0,decay(H*.030f),0,0});
      run(@"gridHaze",P.gw,P.gh);
      pass(F4{0,0,0,decay(H*.08f)});
      run(@"localContrast",w,h);
      [c setBuffer:light offset:0 atIndex:2];
    }
    if(P.bloom){
      run(@"bloomSource",w,h);
      blur(light,kBloom);
      [c setBuffer:img offset:0 atIndex:1];[c setBuffer:light offset:0 atIndex:2];
      run(@"bloomApply",w,h);
    }
    if(P.film){
      if(P.bloom||P.depth)run(@"scene",w,h);
      if(P.halo||P.crisp){
        blur(light,kHalo);
        [c setBuffer:img offset:0 atIndex:1];[c setBuffer:light offset:0 atIndex:2];
      }
    }
    [c setTexture:oY atIndex:0];[c setTexture:oUV atIndex:1];
    if(result){[c setBuffer:result offset:0 atIndex:6];run(@"frameOut",w,h);}
    else if(view)run(@"show",w,h);
    else run(@"finish",oY.width/2,oY.height/2);
    [c endEncoding];
    [cb addCompletedHandler:^(id<MTLCommandBuffer>){release();}];
    if(!into)[cb commit];
    return cb;
  }
};
// --gpu-check clip: compare the GPU export frames with Edit::render + pack.
static int gpuCheck(NSArray<NSString *> *args){
  if(args.count<3 || !loadCatalog())return 2;
  auto url=[NSURL fileURLWithPath:args[2]];
  auto look=[&](NSString *name){return (int)[[catalog valueForKey:@"name"] indexOfObject:name];};
  struct Case { NSString *name; int look; vector<pair<int,float>> set; };
  vector<Case> cases={
    {@"Goldene Stunde",look(@"Goldene Stunde"),{}},
    {@"Teal & Orange, Kontrast, Lichtschein, weiche Lichter",look(@"Teal & Orange"),
      {{Contrast,40},{Shadows,-30},{Highlights,25},{Scatter,60},{Shoulder,70},{Exposure,.6f},{Warmth,30}}},
    {@"Portra 400, Halation, Korn, Schärfe +",look(@"Portra 400"),
      {{Glow,80},{HaloRadius,3},{Dust,60},{GrainColor,70},{Crisp,60},{Density,-40},{TintAxis,-50}}},
    {@"Goldene Stunde, Schärfe −, Fotoabgleich",look(@"Goldene Stunde"),{{Crisp,-70},{Skin,0}}},
    {@"Lokaler Kontrast 100, Lichtschein, Halation",look(@"Teal & Orange"),{{Depth,100},{Scatter,40},{Glow,50}}},
    {@"Lokaler Kontrast 35",look(@"Goldene Stunde"),{{Depth,35}}},
  };
  int hdrOutput=[args containsObject:@"--mobile"]?2:[args containsObject:@"--hdr"];
  int bad=0;
  for(auto &k:cases){
    Edit e;e.choose(k.look);
    for(auto [d,x]:k.set)e.v[d]=x;
    if(k.name.length && [k.name hasSuffix:@"Fotoabgleich"])
      e.fit.decode("0.05 0.2 0.4 0.6 0.85 0.01 0.02 0.03 -0.02 -0.01 0 0.3 "
                   "0.08 0.25 0.45 0.62 0.9 0.04 0.03 0.05 -0.05 -0.02 0.01 0.25");
    LW::Movie m;
    if(!m.open(url)||!m.seek(1.5))return 3;
    if(m.hdrTransfer)e.mode=2;
    auto encode=Develop::make(e,m,hdrOutput);
    if(!encode){NSLog(@"GPU nicht verfügbar");return 4;}
    long worst=0,off=0,total=0;
    for(int n=0;n<3;n++){
      CMSampleBufferRef s=[m.out copyNextSampleBuffer];
      if(!s)return 5;
      auto p=unpack(m,s);
      int time=p->time;
      CVPixelBufferRef a=nullptr,b=nullptr;
      NSDictionary *attrs=@{(id)kCVPixelBufferIOSurfacePropertiesKey:@{},(id)kCVPixelBufferMetalCompatibilityKey:@YES};
      CVPixelBufferCreate(nullptr,p->w,p->h,kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange,(__bridge CFDictionaryRef)attrs,&a);
      CVPixelBufferCreate(nullptr,p->w,p->h,kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange,(__bridge CFDictionaryRef)attrs,&b);
      pack(e.render(*p),a,p->w,p->h,hdrOutput);
      [encode(CMSampleBufferGetImageBuffer(s),b,time) waitUntilCompleted];
      CVPixelBufferLockBaseAddress(a,0);CVPixelBufferLockBaseAddress(b,0);
      for(int pl=0;pl<2;pl++){
        auto pa=(uint16_t *)CVPixelBufferGetBaseAddressOfPlane(a,pl),pb=(uint16_t *)CVPixelBufferGetBaseAddressOfPlane(b,pl);
        size_t stride=CVPixelBufferGetBytesPerRowOfPlane(a,pl)/2,width=CVPixelBufferGetWidthOfPlane(a,pl)*(pl+1);
        for(size_t j=0;j<CVPixelBufferGetHeightOfPlane(a,pl);j++)for(size_t i=0;i<width;i++){
          long d=labs(long(pa[j*stride+i]>>6)-long(pb[j*stride+i]>>6));
          worst=max(worst,d);off+=d>0;total++;
        }
      }
      CVPixelBufferUnlockBaseAddress(a,0);CVPixelBufferUnlockBaseAddress(b,0);
      CVPixelBufferRelease(a);CVPixelBufferRelease(b);CFRelease(s);
    }
    printf("%-50s max %ld Codewert(e), abweichend %.3f %%\n",k.name.UTF8String,worst,100.*off/total);
    bad+=worst>1;
  }
  return bad?1:0;
}
}
