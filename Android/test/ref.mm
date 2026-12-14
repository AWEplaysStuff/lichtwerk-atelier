// Reference frames for the Android parity test: source planes, Edit::render + pack, Metal, and the parameters.
#include "../../Atelier/Batch.h"
static_assert(sizeof(atelier::GPUParams)==328);
using namespace atelier;
static void planes(CVPixelBufferRef b,FILE *f){
  CVPixelBufferLockBaseAddress(b,0);
  for(int pl=0;pl<2;pl++){
    auto p=(uint8_t *)CVPixelBufferGetBaseAddressOfPlane(b,pl);size_t stride=CVPixelBufferGetBytesPerRowOfPlane(b,pl);
    size_t row=CVPixelBufferGetWidthOfPlane(b,pl)*2*(pl+1);
    for(size_t j=0;j<CVPixelBufferGetHeightOfPlane(b,pl);j++)fwrite(p+j*stride,1,row,f);
  }
  CVPixelBufferUnlockBaseAddress(b,0);
}
int main(int argc,char **argv){ @autoreleasepool {
  if(!loadCatalog())return 2;
  auto url=[NSURL fileURLWithPath:@(argv[1])];NSString *dir=@(argv[2]);
  auto look=[&](NSString *name){return (int)[[catalog valueForKey:@"name"] indexOfObject:name];};
  struct Case { const char *name; int look; vector<pair<int,float>> set; };
  vector<Case> cases={
    {"camera",look(@"Goldene Stunde"),{}},
    {"mobile",look(@"Goldene Stunde"),{}},
    {"hdr",look(@"Goldene Stunde"),{}},
    {"goldene",look(@"Goldene Stunde"),{}},
    {"teal",look(@"Teal & Orange"),{{Contrast,40},{Shadows,-30},{Highlights,25},{Scatter,60},{Shoulder,70},{Exposure,.6f},{Warmth,30}}},
    {"portra",look(@"Portra 400"),{{Glow,80},{HaloRadius,3},{Dust,60},{GrainColor,70},{Crisp,60},{Density,-40},{TintAxis,-50},{Edges,40}}},
    {"weich",look(@"Goldene Stunde"),{{Crisp,-70},{Skin,0}}},
    {"tiefe",look(@"Teal & Orange"),{{Depth,100},{Scatter,40},{Glow,50}}},
    {"tiefe35",look(@"Goldene Stunde"),{{Depth,35}}},
  };
  for(auto &k:cases){
    Edit e;e.choose(k.look);
    for(auto [d,x]:k.set)e.v[d]=x;
    LW::Movie m;
    if(!m.open(url)||!m.seek(1.5))return 3;
    if(m.hdrTransfer)e.mode=2;
    auto d=Develop::open(e,m);
    if(!d)return 4;
    CMSampleBufferRef s=[m.out copyNextSampleBuffer];
    auto p=unpack(m,s);
    NSDictionary *attrs=@{(id)kCVPixelBufferIOSurfacePropertiesKey:@{},(id)kCVPixelBufferMetalCompatibilityKey:@YES};
    CVPixelBufferRef a=nullptr,b=nullptr;
    bool camera=!strcmp(k.name,"camera");
    int w=camera&&d->P.swap?p->h:p->w,h=camera&&d->P.swap?p->w:p->h;
    CVPixelBufferCreate(nullptr,w,h,kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange,(__bridge CFDictionaryRef)attrs,&a);
    CVPixelBufferCreate(nullptr,w,h,kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange,(__bridge CFDictionaryRef)attrs,&b);
    d->P.hdrOutput=camera?3:!strcmp(k.name,"mobile")?2:!strcmp(k.name,"hdr");
    auto frame=e.render(*p);
    if(camera){
      auto oriented=frame;
      for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int i=d->P.swap?y:x,j=d->P.swap?x:y;
        if(d->P.flipX)i=p->w-1-i;
        if(d->P.flipY)j=p->h-1-j;
        frame[y*w+x]=oriented[j*p->w+i];
      }
    }
    pack(frame,a,w,h,d->P.hdrOutput,camera&&!m.hdrTransfer);
    [d->frame(CMSampleBufferGetImageBuffer(s),b,p->time) waitUntilCompleted];
    auto in=CMSampleBufferGetImageBuffer(s);
    FILE *f=fopen([dir stringByAppendingFormat:@"/%s.bin",k.name].UTF8String,"wb");
    int head[5]={(int)CVPixelBufferGetWidth(in),(int)CVPixelBufferGetHeight(in),p->w,p->h,e.look};
    fwrite(head,4,5,f);fwrite(&d->P,sizeof(GPUParams),1,f);fwrite(&d->kHalo,16,1,f);fwrite(&d->kBloom,16,1,f);
    planes(in,f);planes(a,f);planes(b,f);fclose(f);
    printf("%s: %dx%d -> %dx%d, mode %d\n",k.name,head[0],head[1],head[2],head[3],d->P.mode);
    CFRelease(s);CVPixelBufferRelease(a);CVPixelBufferRelease(b);
  }
  return 0;
}}
