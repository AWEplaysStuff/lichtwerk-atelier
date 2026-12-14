#pragma once
// Signal in display RGB. Positions on the tone scale are independent of
// the frame histogram so a pan into snow cannot change the whole exposure.
namespace develop {
struct Stock {
  float curve[9];           // luminance at multiples of 1/8
  float saturation, green, blue, amber; // channel-family density
  float shadeR, shadeB, sunR, sunB;     // red/blue offsets, luma preserved
  float relief, atmosphere;             // medium contrast and light spread
};
constexpr Stock stocks[] = {
  // 01 Winterwald
  {{.009,.070,.184,.338,.527,.726,.885,.961,.996},1.20,1.32,1.08,1.24, -.031,.039,.008,-.007, .66,.028},
  // 02 Kinosaal
  {{.012,.055,.135,.258,.436,.663,.833,.932,.986},1.17,.80,.85,1.40, -.047,.032,.046,-.074, .62,.052},
  // 03 Honig
  {{.026,.091,.206,.385,.593,.766,.858,.927,.986},1.03,.86,.68,1.22, -.018,.012,.062,-.117, .25,.091},
  // 04 Nordsee
  {{.025,.086,.173,.286,.413,.567,.727,.866,.963},.77,.68,1.10,1.17, -.046,.025,-.009,.006, .40,.105},
  // 05 Porträt
  {{.017,.084,.218,.398,.58,.728,.846,.934,.993},1.01,.81,.90,1.11, -.012,.017,.024,-.032, .17,.025},
  // 06 Wald
  {{.006,.052,.143,.301,.51,.698,.812,.914,.992},1.28,1.47,.72,1.26, -.022,-.013,.028,-.049, .78,.016},
  // 07 Neon
  {{.011,.052,.141,.285,.462,.651,.823,.95,1},1.41,.63,1.35,1.14, -.037,.101,.102,.049, .42,.036},
  // 08 Erinnerung
  {{.069,.138,.25,.414,.586,.708,.792,.861,.938},.82,.76,.76,1.28, -.013,.028,.055,-.065, .13,.135},
  // 09 Silber
  {{.005,.041,.125,.301,.559,.774,.91,.971,1},0,1,1,1, 0,0,0,0, .85,.025},
  // 10 Papier
  {{.058,.129,.247,.408,.572,.687,.779,.884,.963},0,1,1,1, 0,0,0,0, .23,.072},
  // 11 Nachtfahrt
  {{.008,.038,.087,.172,.31,.491,.714,.914,.998},1.18,.67,.95,1.52, -.042,.059,.096,-.137, .57,.030},
  // 12 Neutral (bypassed)
  {{0,.125,.25,.375,.5,.625,.75,.875,1},1,1,1,1, 0,0,0,0, 0,0},
  // 13 Schneeprint
  {{.012,.069,.189,.414,.651,.799,.898,.958,.999},1.11,1.21,.97,1.18, -.024,.033,.004,-.009, .56,.055},
  // 14 Polarnacht
  {{.011,.04,.103,.188,.29,.429,.601,.816,.979},.92,.76,1.28,1.35, -.039,.084,-.014,.028, .52,.052},
  // 15 Tagesfilm
  {{.009,.073,.194,.363,.548,.699,.837,.941,1},1.23,1.21,1.19,1.23, -.015,.013,.017,-.022, .45,.021},
  // 16 Bernstein
  {{.023,.078,.171,.312,.516,.711,.829,.911,.974},1.14,.76,.64,1.18, .016,.026,.065,-.093, .27,.062},
  // 17 Nadelwald
  {{.009,.047,.124,.223,.384,.569,.754,.888,.972},1.13,1.65,.72,1.40, -.035,-.005,.013,-.024, .67,.068},
  // 18 Blaustunde
  {{.019,.067,.153,.279,.423,.614,.802,.929,.998},1.18,.86,1.16,1.27, -.027,.079,.049,-.024, .38,.091}
};
static_assert(std::size(stocks) == std::size(looks));

// Monotone cubic Hermite. Harmonic means keep the toe and shoulder
// continuous and prevent overshoot even on the steeper print curves.
inline float tone(const Stock &s, float y) {
  float x = sat(y)*8;
  int i = min(7,int(x));
  float u = x-i;
  auto p = s.curve+i;
  float d = p[1]-p[0], a = i ? p[0]-p[-1] : d, b = i<7 ? p[2]-p[1] : d;
  float m = 2*a*d/(a+d), n = 2*b*d/(b+d);
  return p[0]+u*(m+u*(3*d-2*m-n+u*(m+n-2*d)));
}
inline C bias(float r,float b) {
  return C{r,-(.2126f*r+.0722f*b)/.7152f,b};
}
inline C print(C c, int index, float skin) {
  const auto &s = stocks[index];
  float y = sat(yof(c)), span = hi(c)-lo(c);
  float q = 1.f/(span+.014f);
  float green = smooth((c.g-max(c.r,c.b))*q*1.6f);
  float blue = smooth((c.b-c.r)*q);
  float amber = smooth((c.r-c.b)*q)*smooth((c.g-c.b)*q*2.5f);
  float z = tone(s,y);
  // Let warm subjects come forward. Separate the darker foliage and
  // sky by luminance as well as by colour, including on B&W stocks.
  float env = 4*z*(1-z);
  z += env*smooth(span*8)*(amber*.058f-green*.051f-blue*.029f);
  // Preserve the key light on skin, earth and wood even on low-key stocks.
  // Limit the lift to darker midtones and taper it off on saturated colours.
  float warm = smooth((c.r-c.g)*19)*smooth((c.g-c.b+.009f)*26);
  z += warm * smooth(y*5) * (1-smooth((y-.28f)*3)) *
       (1-smooth(span*2.7f)) * (.083f + .72f*max(0.f,y-z));
  if (!s.saturation) return rgb(z);
  float density = 1+(s.green-1)*green+(s.blue-1)*blue+(s.amber-1)*amber;
  C d = c-yof(c);
  d *= (1+(density*s.saturation-1)*(1-smooth(span*1.55f))) *
       (.44f+.56f*smooth(z*6)) * (.99f-.54f*smooth((z-.68f)*3.2f));
  // Offset colour only inside a tonal band. Both extremes converge to
  // neutral. The green bias cools yellow-green vegetation selectively.
  d += bias(-.049f,.024f)*green*env*smooth(span*10);
  float shade = smooth((.53f-y)/.31f)*smooth(z/.20f);
  float sun = smooth((y-.42f)/.30f)*smooth((1-z)/.24f);
  d += (bias(s.shadeR,s.shadeB)*shade + bias(s.sunR,s.sunB)*sun) *
       (1-.76f*smooth(span*3)) * (1-skin);
  return rgb(z)+d;
}

// Estimate local light and contrast at two scales on a reduced grid.
// Blur first and second moments separately so strong silhouettes can
// suppress edge enhancement. No per-frame auto levels or temporal state.
inline void light(Frame &f,int w,int h,const Stock &s,float amount,bool blendEdge=false) {
  if (!amount || (!s.relief && !s.atmosphere)) return;
  int step = max(1,h/180), W=(w+step-1)/step, H=(h+step-1)/step;
  vector<float> near(W*H), square(W*H);
  film::rows(H,[&](int j){
    for(int i=0;i<W;i++){
      float a=0,b=0;
      int xmax=min(w,(i+1)*step), ymax=min(h,(j+1)*step);
      for(int y=j*step;y<ymax;y++)
        for(int x=i*step;x<xmax;x++){
          float v=yof(f[y*w+x]); a+=v; b+=v*v;
        }
      float n=(xmax-i*step)*(ymax-j*step);
      near[j*W+i]=a/n; square[j*W+i]=b/n;
    }
  });
  film::blur(near,W,H,H*.005f);
  auto wide=near;
  film::blur(wide,W,H,H*.030f);
  film::blur(square,W,H,H*.0304f);
  // Haze must vary slowly: computed per pixel it followed each tree outline
  // and left cloudy patches in snow and sky. Build it on the grid and blur
  // it wide before use (Claude).
  vector<float> haze(W*H);
  for(int k=0;k<W*H;k++){
    float v=max(0.f,square[k]-wide[k]*wide[k]);
    haze[k]=smooth((wide[k]-.12f)*4.3f)*smooth(v*320)*(1-smooth(v*30));
  }
  film::blur(haze,W,H,H*.08f);
  film::rows(h,[&](int j){
    float fy=max(0.f,(j+.5f)/step-.5f);
    int row=int(fy), next=min(H-1,row+1);
    fy-=row;
    for(int x=0;x<w;x++){
      float fx=max(0.f,(x+.5f)/step-.5f);
      int a=int(fx), b=min(W-1,a+1);
      fx-=a;
      auto sample=[&](const vector<float> &p){
        auto r=[&](int k){return p[k*W+a]*(1-fx)+p[k*W+b]*fx;};
        return r(row)*(1-fy)+r(next)*fy;
      };
      C &c=f[j*w+x];
      float y=yof(c), mean=sample(wide), local=sample(near);
      float variance=max(0.f,sample(square)-mean*mean);
      float delta=local-mean;
      float detail=(delta+.14f*(y-local))/(1+35*variance+29*delta*delta);
      float mist=sample(haze);
      // Subdue fine contrast in diffuse light without softening outlines.
      float air=mist*(1-smooth((mean-.49f)*3.5f));
      // Open low-contrast distant layers. Anchor textured shadows while
      // leaving diffuse whites and hard boundaries alone.
      float body=(smooth((mean-.20f)*3)-.5f)*smooth(variance*48);
      // Keep atmospheric lift on textured layers, away from silhouettes
      // and uniform fields, so equal grey patches retain local contrast.
      float layer=1-smooth(fabsf(delta)*5);
      float dy=s.relief*(detail*(1-.45f*air*layer)+.090f*body*layer) +
               s.atmosphere*layer*(mist + air*(.45f + 1.6f*(mean-y)));
      float envelope=4*y*(1-y);
      float offset=amount*envelope*dy;
      if (offset != 0) {
        C shifted=c+offset;
        float over=max(-lo(shifted),hi(shifted)-1.f);
        // Fade in gamut compression over the first 1% of overshoot. A hard
        // switch causes saturated pixels to flicker when rounding crosses 1.
        c=shifted;
        if(over>0){
          c=limit(gamut(shifted));
          if(blendEdge)c=mix(limit(shifted),c,smooth(over*100.f));
        }
      }
    }
  });
}
} // namespace develop
