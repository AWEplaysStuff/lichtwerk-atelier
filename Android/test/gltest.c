#include <math.h>
#include <unistd.h>
// Compile develop.comp kernels with ANGLE (GLES 3.1) to validate them; optional run test.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef void* P; typedef int I; typedef unsigned U;
#define EGL_NONE 0x3038
static P (*eglGetPlatformDisplayEXT)(U,P,const I*);
static U (*eglInitialize)(P,I*,I*); static U (*eglChooseConfig)(P,const I*,P*,I,I*);
static P (*eglCreateContext)(P,P,P,const I*); static U (*eglMakeCurrent)(P,P,P,P);
static P (*eglCreatePbufferSurface)(P,P,const I*); static U (*eglBindAPI)(U); static I (*eglGetError)(void);
static U (*glCreateShader)(U); static void (*glShaderSource)(U,I,const char**,const I*); static void (*glCompileShader)(U);
static void (*glGetShaderiv)(U,U,I*); static void (*glGetShaderInfoLog)(U,I,I*,char*);
static const char* (*glGetString)(U); static void (*glGetIntegerv)(U,I*);
static U (*glCreateProgram)(void); static void (*glAttachShader)(U,U); static void (*glLinkProgram)(U);
static void (*glGetProgramiv)(U,U,I*); static void (*glGetProgramInfoLog)(U,I,I*,char*);
#define L(h,n) *(void**)&n=dlsym(h,#n); if(!n){fprintf(stderr,"missing %s\n",#n);return 1;}

static void (*glGenBuffers)(I,U*); static void (*glBindBuffer)(U,U); static void (*glBufferData)(U,long,const void*,U);
static void (*glBindBufferBase)(U,U,U); static void (*glUseProgram)(U); static void (*glDispatchCompute)(U,U,U);
static void (*glMemoryBarrier)(U); static void* (*glMapBufferRange)(U,long,long,U); static U (*glUnmapBuffer)(U);
static I (*glGetUniformLocation)(U,const char*); static void (*glUniform4ui)(I,U,U,U,U); static void (*glUniform4f)(I,float,float,float,float);
static void (*glUniform1i)(I,I); static void (*glGenTextures)(I,U*); static void (*glBindTexture)(U,U); static void (*glTexStorage2D)(U,I,U,I,I);
static void (*glTexSubImage2D)(U,I,I,I,I,I,U,U,const void*); static void (*glActiveTexture)(U); static void (*glTexParameteri)(U,U,I); static void (*glPixelStorei)(U,I);
static I (*glGetError)(void);
#define SSBO 0x90D2
static char* src;
static U prog(const char* defs){
  char head[256]; snprintf(head,256,"#version 310 es\n%s\n",defs);
  const char*parts[2]={head,src}; U sh=glCreateShader(0x91B9); glShaderSource(sh,2,parts,0); glCompileShader(sh);
  I ok; glGetShaderiv(sh,0x8B81,&ok); if(!ok){char log[8192];glGetShaderInfoLog(sh,8192,0,log);printf("%s\n%s",defs,log);exit(1);}
  U p=glCreateProgram(); glAttachShader(p,sh); glLinkProgram(p);
  glGetProgramiv(p,0x8B82,&ok); if(!ok){char log[8192]; glGetProgramInfoLog(p,8192,0,log);printf("%s\n%s",defs,log);exit(1);}
  glUseProgram(p); return p;
}
static U buf(long n,const void*d){U b;glGenBuffers(1,&b);glBindBuffer(SSBO,b);glBufferData(SSBO,n<16?16:n,d,0x88EA);return b;}
static void* map(U b,long n){glBindBuffer(SSBO,b);return glMapBufferRange(SSBO,0,n,1);}
static void unmap(void){glUnmapBuffer(SSBO);}
// ParamBlock, std430 = packed 4-byte fields
typedef struct { I w,h,swap,flipX,flipY,full,mode,time; float kr,kb,v[23]; I fit; float src[5],dst[5],r3[3],b3[3],saturation;
  I film,halo,crisp,dust,bloom; float thr,fr,fg,fb,edge,soft,grain,cell,mono,chroma,norm; U seed; float bloomStrength,shoulder;
  I grey,fromX; float line; I depth,gw,gh,step; float amount,relief,atmosphere; I hdrTransfer,hdrOutput; I fw,fh,ox,oy; float scale; I sw,sh,bits,planar,swapUV,nv12;
  float gainR,gainG,gainB,knee; } Params;
static unsigned short h2f_dummy;
static float half2f(unsigned short h){unsigned s=(h>>15)&1,e=(h>>10)&31,m=h&1023;float f;
  if(e==0)f=ldexpf(m,-24);else if(e==31)f=m?NAN:INFINITY;else f=ldexpf(m+1024,e-25);return s?-f:f;}
static unsigned short f2half(float f){ // round to nearest
  unsigned x;memcpy(&x,&f,4);unsigned s=(x>>16)&0x8000;int e=((x>>23)&255)-112;unsigned m=x&0x7fffff;
  if(e<=0)return s; if(e>=31)return s|0x7c00; unsigned h=s|(e<<10)|(m>>13); if(m&0x1000)h++; return h;}
#include <math.h>
static unsigned rnd=12345; static float frand(void){rnd=rnd*1664525u+1013904223u;return (rnd>>8)/16777216.f;}

// Check the actual GPU signals for black, mid-grey and peak white against
// the inverse HLG OOTF and ST 2084, independently of window/display support.
static int previewTest(void){
  const char *test="\nlayout(local_size_x=1) in; layout(std430,binding=7) writeonly buffer Result{float values[];};"
    "void main(){uint i=gl_GlobalInvocationID.x;values[i]=encodeHDR(vec3(float(i)*.5)).g;}";
  char *base=src; src=malloc(strlen(base)+strlen(test)+1);strcpy(src,base);strcat(src,test);
  prog(""); free(src);src=base;
  for(int mode=4;mode<=7;mode++)for(int hdr=0;hdr<=1;hdr++){
    Params p={0};p.hdrOutput=mode;p.hdrTransfer=hdr;
    glBindBufferBase(SSBO,0,buf(sizeof(p),&p));
    U out=buf(16,NULL); glBindBufferBase(SSBO,7,out);
    glDispatchCompute(3,1,1);glMemoryBarrier(0xFFFFFFFF);
    float *result=map(out,16);
    for(int i=0;i<3;i++){
      double v=i*.5,x=mode%2 && i?pow((v+.055)/1.055,2.4):pow(v,2.4);
      double light=.203*x*(1+3*x*x+(!hdr && mode%2==0?.35*(1-x):0));
      double z=pow(light,1./1.2),n=pow(light/10,2610./16384.);
      double expected=mode<6?(z<=1./12?sqrt(3*z):.17883277*log(12*z-.28466892)+.55991073)
          :pow((3424./4096+2413./128*n)/(1+2392./128*n),2523./32);
      if(!isfinite(result[i])||fabs(result[i]-expected)>.001){
        printf("HDR mode %d sample %d: %f expected %f\n",mode,i,result[i],expected);unmap();return 1;
      }
    }
    unmap();
  }
  printf("HLG and PQ preview curves OK\n");return 0;
}
static int blurTest(int n,int lines,int Lv,int floats){
  char defs[128]; snprintf(defs,128,"#define K_blur\n#define L %d\n%s",Lv,floats?"#define BLUR_FLOAT":"");
  U p=prog(defs);
  float k[4]={.9f,.98f,.5f,.995f};
  int ch=4; float*in=malloc(sizeof(float)*n*lines*ch),*ref=malloc(sizeof(float)*n*lines*ch);
  long bytes=(long)n*lines*(floats?16:8); unsigned char*raw=malloc(bytes);
  for(int i=0;i<n*lines*ch;i++){float x=frand()*frand()*4;unsigned short h=f2half(x);in[i]=floats?x:half2f(h);
    if(floats)((float*)raw)[i]=x; else ((unsigned short*)raw)[i]=h;}
  // CPU reference: line l is data[l*n + i], 2 rounds forward+backward
  for(int l=0;l<lines;l++)for(int c=0;c<ch;c++){
    double y[100000]; for(int i=0;i<n;i++)y[i]=in[(l*n+i)*ch+c];
    for(int r=0;r<2;r++){ double v=y[0]; for(int i=0;i<n;i++){v+= (1-k[c])*(y[i]-v); y[i]=v;}
      v=y[n-1]; for(int i=n-1;i>=0;i--){v+=(1-k[c])*(y[i]-v);y[i]=v;} }
    for(int i=0;i<n;i++)ref[(l*n+i)*ch+c]=y[i];
  }
  U b=buf(bytes,raw); glBindBufferBase(SSBO,1,b);
  glUniform4ui(glGetUniformLocation(p,"shape"),n,1,n,lines); glUniform4f(glGetUniformLocation(p,"k"),k[0],k[1],k[2],k[3]);
  glDispatchCompute(lines,1,1); glMemoryBarrier(0x2000|0xFFFFFFFF);
  void*m=map(b,bytes); double worst=0;
  for(int i=0;i<n*lines*ch;i++){float g=floats?((float*)m)[i]:half2f(((unsigned short*)m)[i]);
    double e=fabs(g-ref[i])/(fabs(ref[i])+.05); if(!(e<=worst))worst=isnan(e)?1e9:e;}
  unmap(); printf("blur n=%-5d L=%-2d %s: worst relative error %.2e %s\n",n,Lv,floats?"float":"half ",worst,worst<4e-3?"OK":"FAIL");
  return worst<4e-3?0:1;
}

// P010 round trip: grade (unpack + develop, neutral) -> finish (pack). rot 0 or 90.
static int yuvTest(int W,int H,int rot,int tens){
  int bits=tens?10:8, s=tens?2:1;
  unsigned short*Y=malloc(W*H*2),*UV=malloc(W*H); unsigned char*Y8=malloc(W*H),*UV8=malloc(W*H);
  for(int by=0;by<H/2;by++)for(int bx=0;bx<W/2;bx++){
    // a moderate colour per 2x2 block (in gamut, away from the gamut compressor)
    float yv=.15f+.7f*frand(), u=(frand()-.5f)*.12f, v=(frand()-.5f)*.12f;
    for(int j=0;j<2;j++)for(int i=0;i<2;i++){int yc=(int)(64+876*yv+.5f);Y[(by*2+j)*W+bx*2+i]=yc<<6;Y8[(by*2+j)*W+bx*2+i]=(int)(16+219*yv+.5f);}
    int uc=(int)(512+448*u/.9278f*.9278f*2+.5f), vc=(int)(512+448*v*2+.5f);
    UV[(by*W/2+bx)*2]=uc<<6;UV[(by*W/2+bx)*2+1]=vc<<6;
    UV8[(by*W/2+bx)*2]=(uc+2)>>2;UV8[(by*W/2+bx)*2+1]=(vc+2)>>2;
  }
  U t[2]; glGenTextures(2,t);
  glBindTexture(0x0DE1,t[0]); glTexParameteri(0x0DE1,0x2801,0x2600);glTexParameteri(0x0DE1,0x2800,0x2600);glTexStorage2D(0x0DE1,1,tens?0x8234/*R16UI*/:0x8232/*R8UI*/,W,H);
  glPixelStorei(0x0CF5,1); glTexSubImage2D(0x0DE1,0,0,0,W,H,0x8D94/*RED_INTEGER*/,tens?0x1403:0x1401,tens?(void*)Y:(void*)Y8);
  glBindTexture(0x0DE1,t[1]); glTexParameteri(0x0DE1,0x2801,0x2600);glTexParameteri(0x0DE1,0x2800,0x2600);glTexStorage2D(0x0DE1,1,tens?0x823A/*RG16UI*/:0x8238/*RG8UI*/,W/2,H/2);
  glTexSubImage2D(0x0DE1,0,0,0,W/2,H/2,0x8228/*RG_INTEGER*/,tens?0x1403:0x1401,tens?(void*)UV:(void*)UV8);
  int ow=rot?H:W, oh=rot?W:H;
  Params P; memset(&P,0,sizeof P); P.w=ow;P.h=oh;P.swap=rot!=0;P.flipX=rot!=0;P.mode=2;P.kr=.2126f;P.kb=.0722f;
  P.fw=ow;P.fh=oh;P.scale=1;P.sw=ow;P.sh=oh;P.bits=bits;P.nv12=bits;
  U pb=buf(sizeof P,&P), img=buf((long)ow*oh*8,0), light=buf((long)ow*oh*8,0);
  float tabs[8194]; for(int i=0;i<8194;i++)tabs[i]=0; U tb=buf(sizeof tabs,tabs);
  float cam[4]; U cb=buf(16,cam), lb=buf(16,cam);
  glBindBufferBase(SSBO,0,pb);glBindBufferBase(SSBO,1,cb);glBindBufferBase(SSBO,2,lb);glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,4,light);glBindBufferBase(SSBO,5,tb);
  U g=prog("#define K_grade");
  for(int u=0;u<3;u++){glActiveTexture(0x84C0+u);glBindTexture(0x0DE1,t[u<2?u:1]);}
  glUniform1i(glGetUniformLocation(g,"Yt"),0);glUniform1i(glGetUniformLocation(g,"UVt"),1);glUniform1i(glGetUniformLocation(g,"Vt"),2);
  glDispatchCompute((ow+15)/16,(oh+15)/16,1); glMemoryBarrier(0xFFFFFFFF);
  { unsigned short*im=map(img,64*8); printf("  img0 %.4f in Y %d UV %d %d\n",half2f(im[0]),tens?Y[0]>>6:Y8[0],tens?UV[0]>>6:UV8[0],tens?UV[1]>>6:UV8[1]); unmap(); }
  long ob=tens?(long)ow*oh*3:(long)ow*oh*3/2; U out=buf(ob,0); glBindBufferBase(SSBO,7,out);
  prog("#define K_finish"); glDispatchCompute(((tens?ow/2:ow/4)+15)/16,(oh/2+15)/16,1); glMemoryBarrier(0xFFFFFFFF);
  unsigned char*m=map(out,ob); int worstY=0,worstC=0;
  for(int b=0;b<oh;b++)for(int a=0;a<ow;a++){
    int x=rot?b:a, y=rot?H-1-a:b;  // displayed (a,b) comes from coded (x,y)
    int want=tens?Y[y*W+x]>>6:Y8[y*W+x], got=tens?((unsigned short*)m)[b*ow+a]>>6:m[b*ow+a];
    if(abs(want-got)>worstY)worstY=abs(want-got);
  }
  if(!rot)for(int b=0;b<oh/2;b++)for(int a=0;a<ow/2;a++)for(int c=0;c<2;c++){
    int want=tens?UV[(b*W/2+a)*2+c]>>6:UV8[(b*W/2+a)*2+c];
    int got=tens?((unsigned short*)m)[ow*oh+(b*ow/2+a)*2+c]>>6:m[ow*oh+(b*ow/2+a)*2+c];
    if(abs(want-got)>worstC)worstC=abs(want-got);
  }
  printf("  out Y0 %d\n", tens?((unsigned short*)m)[0]>>6:m[0]);
  unmap();
  int ok=worstY<=1&&worstC<=1;
  printf("%d bit %dx%d rot %3d: Y off by <= %d, chroma <= %d %s\n",bits,W,H,rot,worstY,worstC,ok?"OK":"FAIL");
  return !ok;
}
int main(int argc,char**argv){
  void*e=dlopen("./libEGL.dylib",RTLD_NOW),*g=dlopen("./libGLESv2.dylib",RTLD_NOW);
  L(e,eglGetPlatformDisplayEXT)L(e,eglInitialize)L(e,eglChooseConfig)L(e,eglCreateContext)L(e,eglMakeCurrent)
  L(e,eglCreatePbufferSurface)L(e,eglBindAPI)L(e,eglGetError)
  L(g,glCreateShader)L(g,glShaderSource)L(g,glCompileShader)L(g,glGetShaderiv)L(g,glGetShaderInfoLog)L(g,glGetString)
  L(g,glGetIntegerv)L(g,glCreateProgram)L(g,glAttachShader)L(g,glLinkProgram)L(g,glGetProgramiv)L(g,glGetProgramInfoLog)
  L(g,glGenBuffers)L(g,glBindBuffer)L(g,glBufferData)L(g,glBindBufferBase)L(g,glUseProgram)L(g,glDispatchCompute)L(g,glMemoryBarrier)
  L(g,glMapBufferRange)L(g,glUnmapBuffer)L(g,glGetUniformLocation)L(g,glUniform4ui)L(g,glUniform4f)L(g,glUniform1i)L(g,glGenTextures)
  L(g,glBindTexture)L(g,glTexStorage2D)L(g,glTexSubImage2D)L(g,glActiveTexture)L(g,glTexParameteri)L(g,glPixelStorei)L(g,glGetError)
  I attrs[]={0x3203,0x3450,0x3209,0x3487,EGL_NONE};
  P d=eglGetPlatformDisplayEXT(0x3202,0,attrs); I ma,mi; eglInitialize(d,&ma,&mi);
  I ca[]={0x3040,0x40,0x3033,1,EGL_NONE}; P cfg; I n; eglChooseConfig(d,ca,&cfg,1,&n); eglBindAPI(0x30A0);
  I cx[]={0x3098,3,0x30FB,1,EGL_NONE}; P c=eglCreateContext(d,cfg,0,cx);
  I pa[]={0x3057,1,0x3056,1,EGL_NONE}; P s=eglCreatePbufferSurface(d,cfg,pa); eglMakeCurrent(d,s,s,c);
  FILE*f=fopen(argv[1],"rb"); fseek(f,0,2); long len=ftell(f); rewind(f); src=calloc(len+1,1); fread(src,1,len,f);
  prog("#define K_show");
  int bad=previewTest();
  bad+=blurTest(1000,3,4,0); bad+=blurTest(1920,3,8,0); bad+=blurTest(3840,2,16,0); bad+=blurTest(7000,2,32,0);
  bad+=blurTest(37,5,4,1); bad+=blurTest(1,2,4,1); bad+=blurTest(255,4,4,0);
  bad+=yuvTest(64,48,0,1); bad+=yuvTest(64,48,90,1); bad+=yuvTest(64,48,0,0); bad+=yuvTest(64,48,90,0);
  printf(bad?"%d FAILED\n":"all passed\n",bad); fflush(stdout); _exit(bad);
}
