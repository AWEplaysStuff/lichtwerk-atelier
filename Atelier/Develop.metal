// GPU export path. Each function mirrors the CPU code named in its comment;
// Develop.h checks both against each other (--gpu-check).
#include <metal_stdlib>
using namespace metal;
#include "hdr.h"
struct Params {
  int w,h,swap,flipX,flipY,full,mode,time;
  float kr,kb,v[23];
  int fit;
  float src[5],dst[5],r[3],b[3],saturation;
  int film,halo,crisp,dust,bloom;
  float thr,fr,fg,fb,edge,soft,grain,cell,mono,chroma,norm;
  uint seed;
  float bloomStrength,shoulder;
  int grey,fromX;   // playback: greyscale view, first column to draw (split view)
  float line;       // playback: half width of the split line in pixels, 0 = none
  int depth,gw,gh,step;  // local contrast: on, grid size, grid cell in pixels
  float amount,relief,atmosphere;
  int hdrTransfer,hdrOutput;
};
enum Dial { Strength, Exposure, Contrast, Warmth, Density, Skin, Depth, Glow, Dust, Edges, Reference,
  Shadows, Highlights, TintAxis, Shoulder, Scatter, HaloHue, HaloRadius, HaloCut,
  GrainScale, GrainColor, Crisp, ScatterRadius };
inline float sat(float x){return clamp(x,0.f,1.f);}
inline float yof(float3 c){return .2126f*c.r+.7152f*c.g+.0722f*c.b;}
inline float hi(float3 c){return max(c.r,max(c.g,c.b));}
inline float lo(float3 c){return min(c.r,min(c.g,c.b));}
inline float smooth(float x){x=sat(x);return x*x*(3-2*x);}
inline float3 limit(float3 c){return clamp(c,0.f,1.f);}
inline float3 mixc(float3 a,float3 b,float t){return a+(b-a)*t;}
// engine.h gamut
inline float3 gamut(float3 c){
  float y=sat(yof(c));float3 d=c-y;
  float k=max(hi(d)/max(.0001f,1-y),-lo(d)/max(.0001f,y));
  return k<.9f?c:y+d*((1-.01f/(k-.8f))/k);
}
// engine.h sampleTable / Color.h lookup (same layout, n = 65 or 33)
inline float3 table(device const float4 *t,float3 c,int n){
  c=limit(c)*float(n-1);
  int r=min(n-2,int(c.r)),g=min(n-2,int(c.g)),b=min(n-2,int(c.b));
  device const float4 *p=t+r+n*(g+n*b);
  auto row=[&](int i){return mixc(p[i].xyz,p[i+1].xyz,c.r-r);};
  auto plane=[&](int i){return mixc(row(i),row(i+n),c.g-g);};
  return mixc(plane(0),plane(n*n),c.b-b);
}
// engine.h Fit::apply(c,.6,true)
inline float3 photo(float3 c,constant Params &p){
  float y=yof(c),target=0,prev=0,z=0;
  for(int k=0;k<6;k++){
    float x=k==5?1:p.src[k],v=k==5?1:p.dst[k];
    target+=(v-z)*sat((y-prev)/max(.0001f,x-prev));prev=x;z=v;
  }
  float r=0,b=0;
  for(int j=0;j<3;j++){float w=sat(1-fabs(y*2-j));r+=w*p.r[j];b+=w*p.b[j];}
  float weight=smooth((1-y)*4)*smooth(y*6)*(1-.7f*smooth((hi(c)-lo(c))*3));
  r=(r-.60f*p.r[1])*weight;b=(b-.60f*p.b[1])*weight;
  float3 bias=float3(clamp(r,-.12f,.12f),0,clamp(b,-.12f,.12f));
  bias.g=-yof(bias)/.7152f;
  return gamut(float3(y+.6f*clamp(target-y,-.24f,.24f))+(c-y)*p.saturation+bias*sat(6*y*(1-y)));
}
// film.h lerpTab / toScene / toDisplay with the same tables
inline float lerpTab(device const float *t,float x){
  x=clamp(x,0.f,1.f)*4096;int i=int(x);if(i>=4096)return t[4096];
  return t[i]+(t[i+1]-t[i])*(x-i);
}
inline float toScene(device const float *t,float d){return lerpTab(t,d);}
inline float toDisplay(device const float *t,float s){s=max(s,0.f);return lerpTab(t+4097,sqrt(s/(1+.9f*s)));}
inline float4 sources(float3 s,constant Params &p){
  float y=yof(s),k=y>p.thr*.5f?min((y-p.thr*.5f)/p.thr,1.f):0.f;
  k=k*k*(3-2*k);
  return float4(s.x*k,s.x*k,s.y*k,y);
}
// Color.h Edit::shade (Grade::map for stock 11) + vignette for one pixel.
inline void develop(float3 raw,uint2 xy,constant Params &p,device const float4 *camera,device const float4 *look,
                    device float4 *img,device half4 *light,device const float *tabs){
  constant float *v=p.v;
  raw=p.mode==2?limit(raw):table(camera,raw,65);
  // Grade::map, index 11 with Atelier's defaults (amount 100, range 30, protect 45)
  float3 anchor=raw;
  float y=yof(raw),e=exp2(v[Exposure]*.5f);
  float3 c=raw*(e/(1+y*(e-1)));
  y=yof(c);
  float envelope=4*y*(1-y);
  c+=envelope*(float3(.09f,.012f,-.11f)*(v[Warmth]*.01f)+float3(.04f,-.055f,.05f)*(v[TintAxis]*.01f));
  float dr=c.r-c.g,dg=c.g-c.b;
  float mask=smooth((dr+.01f)*18)*smooth((dg+.015f)*19)*smooth(1-fabs(dr-1.42f*dg)/(.006f*30))*smooth(y*6);
  mask*=smooth((hi(anchor)-lo(anchor))*14);
  float3 result=y+(c-yof(c));
  result=mixc(result,anchor+(yof(result)-yof(anchor)),mask*45*.01f);
  c=limit(gamut(result));
  // Edit::shade
  if(v[Contrast]!=0||v[Shadows]!=0||v[Highlights]!=0){
    float l=yof(c);
    if(l>0){
      float x=sat(l),q0=x+(x-.5f)*4*x*(1-x)*v[Contrast]*(v[Contrast]>0?.0048f:.008f);
      float d=q0<.5f?v[Shadows]:v[Highlights],q=(q0<.5f?q0:1-q0)*2;
      c*=(q0+d*.0014f*16*q*q*(1-q)*(1-q))/l;
    }
  }
  y=yof(c);float rg=c.r-c.g,gb=c.g-c.b,span=hi(c)-lo(c);
  mask=smooth(rg*17)*smooth((gb+.04f)*20)*smooth(y*6)*(1-smooth((fabs(rg-1.5f*gb)/(.035f+span)-.38f)*1.6f));
  float t=v[Strength]*.01f;
  if(t>0)c=mixc(c,table(look,c,33),t*(1-v[Skin]/100.f*mask));
  if(p.fit)c=mixc(c,photo(c,p),.01f*v[Reference]);
  float density=1+v[Density]*.01f;
  if(density!=1){float l=yof(c);c=l+(c-l)*density;}
  float rim=v[Edges]*.01f;
  if(rim>0){
    float u=(xy.x+.5f)/p.w*2-1,w=(xy.y+.5f)/p.h*2-1;
    c*=1-.55f*rim*smooth((sqrt(u*u+w*w)-.55f)/.85f);
  }
  uint i=xy.y*p.w+xy.x;
  c=limit(c);
  if(p.film && !p.bloom && !p.depth){  // the scene kernel, fused
    c=float3(toScene(tabs,c.x),toScene(tabs,c.y),toScene(tabs,c.z));
    if(p.halo||p.crisp)light[i]=half4(sources(c,p));
  }
  img[i]=float4(c,0);
}
// Export.h unpack, then develop()
kernel void grade(texture2d<ushort,access::read> Y [[texture(0)]],texture2d<ushort,access::read> UV [[texture(1)]],
                  constant Params &p [[buffer(0)]],device const float4 *camera [[buffer(1)]],
                  device const float4 *look [[buffer(2)]],device float4 *img [[buffer(3)]],
                  device half4 *light [[buffer(4)]],device const float *tabs [[buffer(5)]],
                  uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  constant float *v=p.v;
  uint a=p.flipX?p.w-1-xy.x:xy.x,b=p.flipY?p.h-1-xy.y:xy.y;
  uint2 s=p.swap?uint2(b,a):uint2(a,b);
  float scaleY=1.f/(64*(p.full?1023:876)),scaleC=1.f/(64*(p.full?1023:896)),black=p.full?0:4096;
  ushort2 ch=UV.read(s/2).xy;
  float yy=(float(Y.read(s).x)-black)*scaleY,U=(float(ch.x)-32768)*scaleC,V=(float(ch.y)-32768)*scaleC;
  float R=yy+2*(1-p.kr)*V,B=yy+2*(1-p.kb)*U,G=(yy-p.kr*R-p.kb*B)/(1-p.kr-p.kb);
  float3 signal=float3(R,G,B);
  develop(p.hdrTransfer?hdr::decode(signal,p.hdrTransfer):signal,xy,p,camera,look,img,light,tabs);
}
// Stills: the decoded preview, already oriented RGB.
kernel void gradeRGB(device const float4 *rgb [[buffer(6)]],
                     constant Params &p [[buffer(0)]],device const float4 *camera [[buffer(1)]],
                     device const float4 *look [[buffer(2)]],device float4 *img [[buffer(3)]],
                     device half4 *light [[buffer(4)]],device const float *tabs [[buffer(5)]],
                     uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  develop(rgb[xy.y*p.w+xy.x].xyz,xy,p,camera,look,img,light,tabs);
}
// Light.h bloom: source, then (after blur) screen blend
kernel void bloomSource(constant Params &p [[buffer(0)]],device const float4 *img [[buffer(1)]],
                        device half4 *light [[buffer(2)]],uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  uint i=xy.y*p.w+xy.x;
  float excess=max(0.f,(yof(img[i].xyz)-.6f)/.4f);
  light[i]=half4(excess*excess);
}
kernel void bloomApply(constant Params &p [[buffer(0)]],device float4 *img [[buffer(1)]],
                       device const half4 *light [[buffer(2)]],uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  uint i=xy.y*p.w+xy.x;
  float3 l=float3(1,.96f,.9f)*(p.bloomStrength*(.55f*float(light[i].x)+.45f*float(light[i].y)));
  img[i].xyz=1-(1-img[i].xyz)*(1-limit(l));
}
// film.h apply, first part: scene light and the halation/diffusion sources
kernel void scene(constant Params &p [[buffer(0)]],device float4 *img [[buffer(1)]],device half4 *light [[buffer(2)]],
                  device const float *tabs [[buffer(3)]],uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  uint i=xy.y*p.w+xy.x;
  float3 f=img[i].xyz,s=float3(toScene(tabs,f.x),toScene(tabs,f.y),toScene(tabs,f.z));
  img[i].xyz=s;
  if(p.halo||p.crisp)light[i]=half4(sources(s,p));
}
// film.h blur, two rounds of forward + backward exponential smoothing along one
// axis (rows and columns commute). A threadgroup holds C neighbouring lines
// (x) split into segments of L samples (y), joined by an affine prefix scan.
// Neighbouring lines keep column reads contiguous.
template<int L>
inline void sweep(thread float4 *t,bool back,float4 k,float4 init,uint pos,uint c,uint C,uint S,threadgroup float4 *sh){
  float4 y=0,a=1-k;
  for(int n=0;n<L;n++){int j=back?L-1-n:n;y+=a*(t[j]-y);t[j]=y;}
  float4 K=1;
  for(int n=0;n<L;n++)K*=k;
  float4 val=y,Kd=K;
  sh[pos*C+c]=val;
  threadgroup_barrier(mem_flags::mem_threadgroup);
  for(uint d=1;d<S;d<<=1){
    float4 other=pos>=d?sh[(pos-d)*C+c]:0;
    threadgroup_barrier(mem_flags::mem_threadgroup);
    if(pos>=d)val+=Kd*other;
    sh[pos*C+c]=val;
    threadgroup_barrier(mem_flags::mem_threadgroup);
    Kd*=Kd;
  }
  float4 yin=(pos?sh[(pos-1)*C+c]:0)+pow(K,float4(pos))*init;
  threadgroup_barrier(mem_flags::mem_threadgroup);
  float4 kk=k;
  for(int n=0;n<L;n++){int j=back?L-1-n:n;t[j]+=kk*yin;kk*=k;}
}
// shape: length, step along a line, step between lines, number of lines
template<int L,class T>
inline void blurLines(device T *data,uint4 shape,float4 k,uint2 tid,uint2 group,uint2 size,
                      threadgroup float4 *sh,threadgroup float4 *edges){
  uint c=tid.x,s=tid.y,C=size.x,S=size.y;
  uint n=shape.x,last=n-1,line=min(group.x*C+c,shape.w-1);
  device T *base=data+line*shape.z;
  float4 t[L];
  for(int j=0;j<L;j++)t[j]=float4(base[min(s*L+j,last)*shape.y]);
  for(int round=0;round<2;round++){
    if(s==0)edges[c]=t[0];
    threadgroup_barrier(mem_flags::mem_threadgroup);
    float4 first=edges[c];
    sweep<L>(t,false,k,first,s,c,C,S,sh);
    if(s==last/L)edges[c]=t[last%L];
    threadgroup_barrier(mem_flags::mem_threadgroup);
    float4 end=edges[c];
    // Padding past the end holds the end value, so the backward run starts there.
    for(int j=0;j<L;j++)if(s*L+j>last)t[j]=end;
    sweep<L>(t,true,k,end,S-1-s,c,C,S,sh);
  }
  if(group.x*C+c<shape.w)
    for(int j=0;j<L;j++)if(s*L+j<n)base[(s*L+j)*shape.y]=T(t[j]);
}
kernel void blurRows(device half4 *data [[buffer(0)]],constant uint4 &shape [[buffer(1)]],constant float4 &k [[buffer(2)]],
                     uint2 tid [[thread_position_in_threadgroup]],uint2 group [[threadgroup_position_in_grid]],
                     uint2 size [[threads_per_threadgroup]]){
  threadgroup float4 sh[1024],edges[64];
  blurLines<8>(data,shape,k,tid,group,size,sh,edges);
}
// Tiled transpose, so the column pass can run as a fast row pass.
// Local contrast works on a small grid; its moments need full float precision.
kernel void blurGrid(device float4 *data [[buffer(0)]],constant uint4 &shape [[buffer(1)]],constant float4 &k [[buffer(2)]],
                     uint2 tid [[thread_position_in_threadgroup]],uint2 group [[threadgroup_position_in_grid]],
                     uint2 size [[threads_per_threadgroup]]){
  threadgroup float4 sh[1024],edges[64];
  blurLines<8>(data,shape,k,tid,group,size,sh,edges);
}
// develop.h light: block means of luma and luma^2 on a grid of step x step pixels
kernel void gridMoments(constant Params &p [[buffer(0)]],device const float4 *img [[buffer(1)]],device float4 *grid [[buffer(2)]],
                        uint2 at [[thread_position_in_grid]]){
  if(at.x>=uint(p.gw)||at.y>=uint(p.gh))return;
  float a=0,b=0;
  int x0=at.x*p.step,y0=at.y*p.step,xmax=min(p.w,x0+p.step),ymax=min(p.h,y0+p.step);
  for(int y=y0;y<ymax;y++)for(int x=x0;x<xmax;x++){float v=yof(img[y*p.w+x].xyz);a+=v;b+=v*v;}
  float n=(xmax-x0)*(ymax-y0);
  grid[at.y*p.gw+at.x]=float4(a/n,a/n,b/n,0);
}
kernel void gridHaze(constant Params &p [[buffer(0)]],device float4 *grid [[buffer(2)]],uint2 at [[thread_position_in_grid]]){
  if(at.x>=uint(p.gw)||at.y>=uint(p.gh))return;
  float4 g=grid[at.y*p.gw+at.x];
  float v=max(0.f,g.z-g.y*g.y);
  grid[at.y*p.gw+at.x].w=smooth((g.y-.12f)*4.3f)*smooth(v*320)*(1-smooth(v*30));
}
kernel void localContrast(constant Params &p [[buffer(0)]],device float4 *img [[buffer(1)]],device const float4 *grid [[buffer(2)]],
                          uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  float fy=max(0.f,(xy.y+.5f)/p.step-.5f);
  int row=int(fy),next=min(p.gh-1,row+1);
  fy-=row;
  float fx=max(0.f,(xy.x+.5f)/p.step-.5f);
  int a=int(fx),b=min(p.gw-1,a+1);
  fx-=a;
  auto r=[&](int k){return grid[k*p.gw+a]*(1-fx)+grid[k*p.gw+b]*fx;};
  float4 g=r(row)*(1-fy)+r(next)*fy;  // near, wide, square, haze
  uint i=xy.y*p.w+xy.x;
  float3 c=img[i].xyz;
  float y=yof(c),mean=g.y,local=g.x;
  float variance=max(0.f,g.z-mean*mean);
  float delta=local-mean;
  float detail=(delta+.14f*(y-local))/(1+35*variance+29*delta*delta);
  float mist=g.w;
  float air=mist*(1-smooth((mean-.49f)*3.5f));
  float body=(smooth((mean-.20f)*3)-.5f)*smooth(variance*48);
  float layer=1-smooth(fabs(delta)*5);
  float dy=p.relief*(detail*(1-.45f*air*layer)+.090f*body*layer)+p.atmosphere*layer*(mist+air*(.45f+1.6f*(mean-y)));
  float envelope=4*y*(1-y);
  float offset=p.amount*envelope*dy;
  if(offset!=0){
    float3 shifted=c+offset;
    float over=max(-lo(shifted),hi(shifted)-1.f);
    c=over>0?mixc(limit(shifted),limit(gamut(shifted)),smooth(over*100.f)):shifted;
  }
  img[i].xyz=c;
}
kernel void transpose(device const half4 *src [[buffer(0)]],device half4 *dst [[buffer(1)]],constant uint2 &size [[buffer(2)]],
                      uint2 tid [[thread_position_in_threadgroup]],uint2 group [[threadgroup_position_in_grid]]){
  threadgroup half4 tile[16][17];
  uint2 at=group*16+tid;
  if(at.x<size.x&&at.y<size.y)tile[tid.y][tid.x]=src[at.y*size.x+at.x];
  threadgroup_barrier(mem_flags::mem_threadgroup);
  uint2 to=group.yx*16+tid;
  if(to.x<size.y&&to.y<size.x)dst[to.y*size.y+to.x]=tile[tid.x][tid.y];
}
// film.h hash / vnoise / grainAt
inline float hash(uint x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return float(x)*2.3283064e-10f-.5f;}
inline float vnoise(float u,float v,uint seed){
  float fu=floor(u),fv=floor(v),tu=u-fu,tv=v-fv;
  uint iu=uint(int(fu)+100000),iv=uint(int(fv)+100000);
  auto hv=[&](uint a,uint b){return hash(a*73856093u^b*19349663u^seed*83492791u);};
  tu=tu*tu*(3-2*tu);tv=tv*tv*(3-2*tv);
  float a=hv(iu,iv)+(hv(iu+1,iv)-hv(iu,iv))*tu;
  float b=hv(iu,iv+1)+(hv(iu+1,iv+1)-hv(iu,iv+1))*tu;
  return a+(b-a)*tv;
}
inline float grainAt(float x,float y,float cell,uint seed){
  return 1.3f*(.7f*vnoise(x/cell,y/cell,seed)+.45f*vnoise(x/(cell*.5f)+17.3f,y/(cell*.5f)+5.1f,seed+7));
}
// film.h apply (rest) and Light.h shoulder for one pixel.
inline float3 output(constant Params &p,device const float4 *img,device const half4 *light,device const float *tabs,uint x,uint row){
    uint at=row*p.w+x;
    float3 f=img[at].xyz;
    if(p.film){
      float3 s=f,l=s;
      if(p.halo){
        float4 src=sources(s,p),bl=float4(light[at]);
        float br=.7f*bl.x+.3f*bl.y;
        float dr=max(br-src.x,0.f),dg=max(bl.z-src.z,0.f);
        l.x+=p.fr*dr;
        l.y+=p.fr*p.fg*.35f*dg;
        l.z+=p.fr*p.fb*.35f*dg;
      }
      if(p.crisp){
        float yc=max(yof(s),1e-5f),b=max(float(light[at].w),1e-5f);
        l*=min(max(pow(yc/b,.9f*p.edge),.6f),1.6f);
        l=l+(l*(b/yc)-l)*(.75f*p.soft);
      }
      l=max(l,0.f);
      if(p.dust){
        float fx=float(x),fy=float(row);
        float n0=grainAt(fx,fy,p.cell,p.seed);
        float nr=vnoise(fx/p.cell,fy/p.cell,p.seed+101),ng=vnoise(fx/p.cell,fy/p.cell,p.seed+202);
        float nb=vnoise(fx/(p.cell*1.4f),fy/(p.cell*1.4f),p.seed+303);
        float3 nc=float3(p.mono*n0+p.chroma*1.6f*nr,p.mono*n0+p.chroma*1.6f*ng,p.mono*n0+p.chroma*1.6f*nb)*p.norm;
        float e=log2(max(yof(l),1e-4f)/.18f);
        float bell=exp(-(e+.3f)*(e+.3f)/(2*2.4f*2.4f));
        float3 sigma=float3(.9f,.8f,1.25f)*(p.grain*1.7f*bell);
        l=float3(l.x*exp2(sigma.x*nc.x),l.y*exp2(sigma.y*nc.y),l.z*exp2(sigma.z*nc.z));
      }
      f=float3(toDisplay(tabs,l.x),toDisplay(tabs,l.y),toDisplay(tabs,l.z));
    }
    if(p.shoulder>0){
      float y=yof(f);
      if(y>.55f){
        float d=max(0.f,y-.55f),out=y-d+d/(1.f+1.55f*sat(p.shoulder)*d);
        f=out+(f-y)*(out/y)*(1-.22f*p.shoulder*smooth((y-.55f)/.45f));
      }
    }
    return f;
}
// Export.h pack. One thread per 2x2 block.
kernel void finish(constant Params &p [[buffer(0)]],device const float4 *img [[buffer(1)]],device const half4 *light [[buffer(2)]],
                   device const float *tabs [[buffer(3)]],texture2d<ushort,access::write> Y [[texture(0)]],
                   texture2d<ushort,access::write> UV [[texture(1)]],uint2 block [[thread_position_in_grid]]){
  if(block.x*2>=Y.get_width()||block.y*2>=Y.get_height())return;
  float3 mean=0;
  for(uint j=0;j<2;j++)for(uint i=0;i<2;i++){
    uint x=block.x*2+i,row=block.y*2+j;
    uint2 xy=uint2(x,row);
    if(p.hdrOutput==3){
      if(p.swap)xy=xy.yx;
      if(p.flipX)xy.x=p.w-1-xy.x;
      if(p.flipY)xy.y=p.h-1-xy.y;
    }
    float3 f=output(p,img,light,tabs,xy.x,xy.y);
    float3 c=p.hdrOutput?hdr::encode(limit(f),p.hdrOutput==2,p.hdrOutput==3 && !p.hdrTransfer):limit(f);
    mean+=c*.25f;
    Y.write(ushort(int(64.5f+876*(p.hdrOutput?hdr::luma(c):yof(c)))<<6),uint2(x,row));
  }
  float y=p.hdrOutput?hdr::luma(mean):yof(mean);
  UV.write(ushort4(ushort(int(512.5f+448*(mean.b-y)/(p.hdrOutput?.9407f:.9278f))<<6),ushort(int(512.5f+448*(mean.r-y)/(p.hdrOutput?.7373f:.7874f))<<6),0,0),block);
}
// Playback: the same pixels as the export, before YUV packing, into the view.
kernel void show(constant Params &p [[buffer(0)]],device const float4 *img [[buffer(1)]],device const half4 *light [[buffer(2)]],
                 device const float *tabs [[buffer(3)]],texture2d<half,access::write> view [[texture(0)]],uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h)||int(xy.x)<p.fromX)return;
  float3 c=limit(output(p,img,light,tabs,xy.x,xy.y));
  if(p.grey)c=float3(yof(c));
  if(p.hdrOutput)c=hdr::preview(c,!p.hdrTransfer);
  if(p.line>0 && fabs(float(xy.x)+.5f-p.fromX)<p.line)c=float3(.965f,.961f,.945f);
  view.write(half4(half3(c),1),xy);
}
// Stills: the frame Edit::render returns, for the preview's statistics and images.
kernel void frameOut(constant Params &p [[buffer(0)]],device const float4 *img [[buffer(1)]],device const half4 *light [[buffer(2)]],
                     device const float *tabs [[buffer(3)]],device float4 *out [[buffer(6)]],uint2 xy [[thread_position_in_grid]]){
  if(xy.x>=uint(p.w)||xy.y>=uint(p.h))return;
  out[xy.y*p.w+xy.x]=float4(limit(output(p,img,light,tabs,xy.x,xy.y)),0);
}
