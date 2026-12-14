// Shared by Movie::read, the CPU encoder and Develop.metal (inlined by build.sh).
namespace hdr {
#ifdef __METAL_VERSION__
using Pixel = float3;
#else
using Pixel = C;
#endif
inline float luma(Pixel c){return .2627f*c.r+.6780f*c.g+.0593f*c.b;}
inline float peak(Pixel c){return max(c.r,max(c.g,c.b));}
inline float hlg(float x){
  return x<=1.f/12.f?sqrt(3.f*x):.17883277f*log(12.f*x-.28466892f)+.55991073f;
}
// Expand bright colours in display light. Preserve channel ratios and black.
// 203 nit reference white, up to 4x at the peak on a 1000 nit HLG display.
inline float gain(float x,bool mobile,bool camera){
  return 1.f+3.f*x*x+(mobile?.8f*(1.f-x):0.f)+(camera?.35f*(1.f-x):0.f);
}
// Linear sRGB for macOS EDR, before HLG packing and the BT.2020 matrix.
inline Pixel preview(Pixel c,bool camera){
  Pixel d={pow(c.r,2.4f),pow(c.g,2.4f),pow(c.b,2.4f)};
  d*=gain(peak(d),false,camera);
  return d;
}
inline Pixel encode(Pixel c,bool mobile,bool camera=false){
  Pixel d={pow(c.r,2.4f),pow(c.g,2.4f),pow(c.b,2.4f)};
  float x=peak(d);
  Pixel wide={.627404f*d.r+.329283f*d.g+.043313f*d.b,
              .069097f*d.r+.919540f*d.g+.011363f*d.b,
              .016391f*d.r+.088013f*d.g+.895596f*d.b};
  // Mobile HLG raises midtones by up to 0.8 stops, preserving black and peak.
  wide*=.203f*gain(x,mobile,camera);
  wide*=pow(max(luma(wide),1e-10f),-1.f/6.f);  // inverse HLG OOTF, gamma 1.2
  return Pixel{hlg(wide.r),hlg(wide.g),hlg(wide.b)};
}
inline float linear(float v,int transfer){
  v=clamp(v,0.f,1.f);
  if(transfer==1)return v<=.5f?v*v/3.f:(exp((v-.55991073f)/.17883277f)+.28466892f)/12.f;
  // ST 2084, scaled to 1000 nits. Compute 1 - v^(1/m2) directly to
  // avoid cancellation in the small denominator at high signal values.
  if(v<=1e-6f)return 0.f;
  float t=-log(v)/78.84375f;
  float d=t*(1.f-t*(.5f-t*(1.f/6.f-t*(1.f/24.f-t*(1.f/120.f-t/720.f)))));
  return 10.f*pow(max(.1640625f-d,0.f)/(.1640625f+18.6875f*d),1.f/.1593017578125f);
}
// Return to the looks' bounded Rec.709 working range before editing HLG or PQ.
inline Pixel decode(Pixel c,int transfer){
  Pixel w={linear(c.r,transfer),linear(c.g,transfer),linear(c.b,transfer)};
  if(transfer==1)w*=pow(luma(w),.2f);
  Pixel d={1.660491f*w.r-.587641f*w.g-.072850f*w.b,
           -.124550f*w.r+1.132900f*w.g-.008350f*w.b,
           -.018151f*w.r-.100579f*w.g+1.118730f*w.b};
  float m=peak(d);
  if(m<=0.f)return Pixel{0,0,0};
  float y=min(4.f,m/.203f),x=min(1.f,y);
  // Invert y = x + 3x^3.
  for(int i=0;i<5;i++)x-=(x*(1.f+3.f*x*x)-y)/(1.f+9.f*x*x);
  d*=x/m;
  return Pixel{pow(max(d.r,0.f),1.f/2.4f),pow(max(d.g,0.f),1.f/2.4f),pow(max(d.b,0.f),1.f/2.4f)};
}
}
