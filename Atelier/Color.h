#pragma once
#include "Export.h"
#include "Light.h"
namespace atelier {
constexpr int N=33, volume=N*N*N;
static NSArray<NSDictionary *> *catalog;
static vector<C> grids;
static bool loadCatalog() {
  NSString *path=NSBundle.mainBundle.resourcePath;
  NSData *data=[NSData dataWithContentsOfFile:[path stringByAppendingPathComponent:@"colors.bin"]];
  NSData *json=[NSData dataWithContentsOfFile:[path stringByAppendingPathComponent:@"looks.json"]];
  if (!json || !data) return false;
  catalog=[NSJSONSerialization JSONObjectWithData:json options:0 error:nil];
  if (catalog.count!=18 || data.length!=catalog.count*volume*3*sizeof(float)) return false;
  auto p=(const float *)data.bytes;
  grids.resize(volume*catalog.count);
  for(auto &c:grids){ c=C{p[0],p[1],p[2]}; p+=3; }
  return true;
}
inline C lookup(C x,int id) {
  x=limit(x)*float(N-1);
  int r=min(N-2,int(x.r)),g=min(N-2,int(x.g)),b=min(N-2,int(x.b));
  auto p=grids.data()+volume*id+r+N*(g+N*b);
  auto row=[&](int i){return mix(p[i],p[i+1],x.r-r);};
  auto plane=[&](int i){return mix(row(i),row(i+N),x.g-g);};
  return mix(plane(0),plane(N*N),x.b-b);
}
enum Dial { Strength, Exposure, Contrast, Warmth, Density, Skin, Depth, Glow, Dust, Edges, Reference,
  Shadows, Highlights, TintAxis, Shoulder, Scatter, HaloHue, HaloRadius, HaloCut,
  GrainScale, GrainColor, Crisp, ScatterRadius,
  RawTemp, RawTint, RawExposure, RawTone, RawNoise, RawChroma, RawSharp,  // photos only (Photo.h)
  Dials };
struct Control { NSString *name; float low,high,initial; };
static const Control controls[]={
  {@"Lookstärke",0,100,50},{@"Belichtung",-2,2,0},{@"Kontrast",-100,100,0},
  {@"Wärme",-100,100,0},{@"Farbdichte",-100,100,0},{@"Hauttöne schützen",0,100,80},
  {@"Lokaler Kontrast",0,100,0},{@"Halation",0,100,0},{@"Filmkorn",0,100,0},
  {@"Vignette",0,100,0},{@"Fotoanteil",0,100,40},
  {@"Tiefen",-100,100,0},{@"Lichter",-100,100,0},{@"Tönung",-100,100,0},
  {@"Weiche Lichter",0,100,0},{@"Lichtschein",0,100,0},{@"Rot bis Gold",0,100,28},
  {@"Halationsradius",2,42,9},{@"Lichtschwelle",35,95,71},{@"Korngröße",.5f,4,1.5f},
  {@"Farbiges Korn",0,100,12},{@"Schärfe",-100,100,0},{@"Streuweite",3,64,18},
  {@"Farbtemperatur",-100,100,0},{@"Grün bis Magenta",-100,100,0},{@"RAW-Belichtung",-3,3,0},
  {@"Lichter retten",0,100,0},{@"Rauschminderung",0,100,0},{@"Farbrauschen",0,100,50},{@"Feinzeichnung",0,100,50}
};
static_assert(std::size(controls)==Dials);
struct Edit {
  int look=0,mode=0;
  float v[Dials]={};
  Fit fit;
  NSString *photoName=nil;
  Edit(){ for(int i=0;i<Dials;i++) v[i]=controls[i].initial; }
  void choose(int id) {
    look=id;
    auto d=catalog[id];
    v[Glow]=roundf([d[@"glow"] floatValue]*100);
    v[Dust]=roundf([d[@"grain"] floatValue]*100);
    v[Edges]=roundf([d[@"vignette"] floatValue]*100);
  }
  float curve(float x) const {
    // Limit both local slopes. Even the strongest settings keep the ramp monotonic.
    float a=x+(x-.5f)*4*x*(1-x)*v[Contrast]*(v[Contrast]>0?.0048f:.008f);
    float d=a<.5f?v[Shadows]:v[Highlights];
    float q=(a<.5f?a:1-a)*2;
    return a+d*.0014f*16*q*q*(1-q)*(1-q);
  }
  // Match Lichtwerk's film stage. Look strength belongs to the colour LUT
  // only. In particular, a 0 % look must leave manual optical effects intact.
  film::Params filmSettings() const {
    film::Params fp;
    fp.glow=.6f*v[Glow]*.01f;
    fp.radius=v[HaloRadius];
    fp.hue=v[HaloHue]*.01f;
    fp.cut=v[HaloCut]*.01f;
    fp.dust=v[Dust]*.01f;
    fp.color=v[GrainColor]*.01f;
    fp.size=v[GrainScale];
    fp.edge=max(0.f,v[Crisp])*.01f;
    fp.soft=max(0.f,-v[Crisp])*.005f;
    return fp;
  }
  Grade grade() const {
    // Neutral stock 11 has no spatial processing. Its map includes gamut
    // handling and camera-space corrections, so fuse it into the LUT pass.
    Grade g;
    g.index=11;g.mode=mode;
    g.p[::exposure]=v[Exposure];g.p[::temp]=v[Warmth];g.p[::tint]=v[TintAxis];
    return g;
  }
  // Everything before the vignette. A pure function of limit(input), so the
  // GPU export can bake it into a table (see Develop.h).
  C shade(const Grade &g,C in) const {
    const float t=v[Strength]*.01f, protection=v[Skin]/100.f;
    const float density=1+v[Density]*.01f;
    C c=g.map(in);
    if(v[Contrast]||v[Shadows]||v[Highlights]){
      float l=yof(c);
      if(l>0)c*=curve(sat(l))/l;
    }
    float y=yof(c),rg=c.r-c.g,gb=c.g-c.b,span=hi(c)-lo(c);
    float mask=smooth(rg*17)*smooth((gb+.04f)*20)*smooth(y*6)*
      (1-smooth((fabsf(rg-1.5f*gb)/(.035f+span)-.38f)*1.6f));
    if(t>0)c=mix(c,lookup(c,look),t*(1-protection*mask));
    if(fit.active)c=mix(c,fit.apply(c,.6f,true),.01f*v[Reference]);
    if(density!=1){float l=yof(c);c=rgb(l)+(c-rgb(l))*density;}
    return c;
  }
  Frame render(const Preview &p) const {
    auto g=grade();
    Frame f(p.pixels.size());
    const float rim=v[Edges]*.01f;
    parallel(p.h,[&](int row){
      for(int x=0;x<p.w;x++){
        int i=row*p.w+x;
        C c=shade(g,p.pixels[i]);
        if(rim>0){
          float u=(x+.5f)/p.w*2-1,w=(row+.5f)/p.h*2-1;
          c*=1-.55f*rim*smooth((sqrtf(u*u+w*w)-.55f)/.85f);
        }
        f[i]=limit(c);
      }
    });
    if(v[Depth]>0)develop::light(f,p.w,p.h,develop::stocks[0],v[Depth]*.01f,true);
    atelierLight::bloom(f,p.w,p.h,v[Scatter]*.01f,v[ScatterRadius]);
    auto fp=filmSettings();
    film::apply(f,p.w,p.h,fp,p.time,[](int){return false;});
    if(v[Shoulder])parallel(p.h,[&](int row){
      for(int i=row*p.w;i<(row+1)*p.w;i++)
        f[i]=atelierLight::shoulder(f[i],v[Shoulder]*.01f);
    });
    return f;
  }
};
// Image::make's "before": stock 11 without any dial.
inline Edit plain(int mode){Edit n;n.mode=mode;for(auto &x:n.v)x=0;return n;}
using Still=std::function<Frame(const Preview &,const Edit &)>;
enum class PreviewMode { SDR, Camera, HDR, Photo };
inline NSData *linearPixels(const Frame &f,int w,int h,PreviewMode mode){
  NSMutableData *data=[NSMutableData dataWithLength:size_t(w)*h*8];
  auto dst=(_Float16 *)data.mutableBytes;
  auto decode=[](float x){return x<=.04045f?x/12.92f:powf((x+.055f)/1.055f,2.4f);};
  parallel(h,[&](int j){
    for(int i=j*w;i<(j+1)*w;i++){
      C c=limit(f[i]);
      if(mode==PreviewMode::Photo){
        c={decode(c.r),decode(c.g),decode(c.b)};
        c*=hdr::gain(hi(c),false,false);
      }else c=hdr::preview(c,mode==PreviewMode::Camera);
      dst[4*i]=c.r;dst[4*i+1]=c.g;dst[4*i+2]=c.b;dst[4*i+3]=1;
    }
  });
  return data;
}
inline id edrImage(const Frame &f,int w,int h,PreviewMode mode){
  auto data=linearPixels(f,w,h,mode);
  auto provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  auto cs=CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
  auto cg=CGImageCreate(w,h,16,64,8*w,cs,kCGBitmapByteOrder16Host|kCGBitmapFloatComponents|kCGImageAlphaPremultipliedLast,
                        provider,nullptr,true,kCGRenderingIntentDefault);
  CGColorSpaceRelease(cs);CGDataProviderRelease(provider);
  if(@available(macOS 15.0,*)){
    if(auto tagged=CGImageCreateCopyWithContentHeadroom(4,cg)){
      CGImageRelease(cg);cg=tagged;
    }
  }
  return CFBridgingRelease(cg);
}
struct Image {
  id hdrAfter=nil,hdrBefore=nil;
  NSImage *after=nil,*before=nil;
  float dark=0,bright=0,mid=0,bias=0;
  array<float,96> bins={};
  // gpu: Edit::render on the GPU (Develop::still), else the CPU.
  void make(const Preview &p,const Edit &edit,bool grey=false,Still gpu=nullptr,PreviewMode mode=PreviewMode::SDR){
    auto f=gpu?gpu(p,edit):edit.render(p);
    auto display=[&](id __strong &extended){
      if(grey) for(auto &c:f)c=rgb(yof(c));
      if(mode!=PreviewMode::SDR)extended=edrImage(f,p.w,p.h,mode);
      return LW::display(f,p.w,p.h);
    };
    int n=0,neutral=0;
    for(size_t i=0;i<f.size();i+=max(size_t(1),f.size()/90000)){
      auto c=f[i];float y=yof(c);
      dark+=hi(c)<.018f;bright+=hi(c)>.992f;mid+=y;
      bins[int(sat(y)*95)]++;n++;
      if(y>.2 && y<.93 && hi(c)-lo(c)<.14f){bias+=c.r-c.b;neutral++;}
    }
    for(auto &x:bins)x=sqrtf(x);
    dark*=100.f/n; bright*=100.f/n;mid/=n;bias=neutral>40?bias/neutral:2;
    after=display(hdrAfter);
    if(gpu)f=gpu(p,plain(edit.mode));
    else {
      Grade baseline;baseline.index=11;baseline.mode=edit.mode;
      parallel(p.h,[&](int j){
        for(int i=j*p.w;i<(j+1)*p.w;i++)f[i]=baseline.map(p.pixels[i]);
      });
    }
    before=display(hdrBefore);
  }
};
}
