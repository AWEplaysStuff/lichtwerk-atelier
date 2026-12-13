#pragma once
// Standalone helpers for both apps. Include after engine.h.
namespace atelierLight {
// Monotonic, unit slope at the knee. At full strength 1 maps to ~0.82.
// Use the same function for the preview curve and the video.
inline float knee(float y,float strength) {
  const float d=max(0.f,y-.55f);
  return y-d+d/(1.f+1.55f*sat(strength)*d);
}
inline C shoulder(C c,float strength) {
  float y=yof(c);
  if(strength<=0 || y<=.55f)return c;
  float out=knee(y,strength);
  return rgb(out)+(c-y)*(out/y)*(1-.22f*strength*smooth((y-.55f)/.45f));
}
// Two-scale warm scatter, matching Lichtwerk's shine at the 18 px
// setting. Preserve the editable spread in Atelier. Blur only the source
// light, never the RGB detail. Normalized radii follow the frame height.
inline void bloom(Frame &f,int w,int h,float strength,float radius) {
  if(strength<=0 || w<=0 || h<=0)return;
  vector<float> near(f.size());
  film::rows(h,[&](int row){
    for(int i=row*w;i<(row+1)*w;i++){
      float excess=max(0.f,(yof(f[i])-.6f)/.4f);
      near[i]=excess*excess;
    }
  });
  auto wide=near;
  float scale=radius/18.f;
  film::blur(near,w,h,h*.012f*scale);
  film::blur(wide,w,h,h*.05f*scale);
  const C tint={1,.96f,.9f};
  film::rows(h,[&](int row){
    for(int i=row*w;i<(row+1)*w;i++){
      C light=tint*(strength*(.55f*near[i]+.45f*wide[i]));
      f[i]=rgb(1)-(rgb(1)-f[i])*(rgb(1)-limit(light));
    }
  });
}
}
