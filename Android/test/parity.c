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
static I (*glGetError)(void); static void (*glUniform2ui_)(I,U,U);
#define SSBO 0x90D2
static char* src;
static U prog(const char* defs){
  char head[256]; snprintf(head,256,"#version 310 es\n%s\n",defs);
  const char*parts[2]={head,src}; U sh=glCreateShader(0x91B9); glShaderSource(sh,2,parts,0); glCompileShader(sh);
  I ok; glGetShaderiv(sh,0x8B81,&ok); if(!ok){char log[8192];glGetShaderInfoLog(sh,8192,0,log);printf("%s\n%s",defs,log);exit(1);}
  U p=glCreateProgram(); glAttachShader(p,sh); glLinkProgram(p); glUseProgram(p); return p;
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


static U progs[64]; static char names[64][64]; static int np=0;
static U get(const char*defs){for(int i=0;i<np;i++)if(!strcmp(names[i],defs)){glUseProgram(progs[i]);return progs[i];}
  strcpy(names[np],defs);return progs[np++]=prog(defs);}
static void run(const char*k,int x,int y){char d[64];snprintf(d,64,"#define K_%s",k);get(d);glDispatchCompute((x+15)/16,(y+15)/16,1);glMemoryBarrier(0xFFFFFFFF);}
static void lines(U data,int floats,int n,int step,int lineStep,int count,const float*k){
  int l=4; while((n+l-1)/l>256)l*=2; char d[96]; snprintf(d,96,"#define K_blur\n#define L %d\n%s",l,floats?"#define BLUR_FLOAT":"");
  U p=get(d); glBindBufferBase(SSBO,1,data);
  glUniform4ui(glGetUniformLocation(p,"shape"),n,step,lineStep,count); glUniform4f(glGetUniformLocation(p,"k"),k[0],k[1],k[2],k[3]);
  glDispatchCompute(count,1,1); glMemoryBarrier(0xFFFFFFFF);
}
static U turned; static int W_,H_;
static void turn(U from,U to,int x,int y){U p=get("#define K_transpose");glBindBufferBase(SSBO,1,from);glBindBufferBase(SSBO,2,to);
    glUniform2ui_(glGetUniformLocation(p,"size"),x,y);glDispatchCompute((x+15)/16,(y+15)/16,1);glMemoryBarrier(0xFFFFFFFF);}
static void blur(U b,const float*k){
  turn(b,turned,W_,H_); lines(turned,0,H_,1,H_,W_,k); turn(turned,b,H_,W_); lines(b,0,W_,1,W_,H_,k);
}
static float decay(float r){return expf(-1.f/fmaxf(.5f,r));}
static void* slurp(const char*path,long*len){FILE*f=fopen(path,"rb");fseek(f,0,2);*len=ftell(f);rewind(f);void*b=malloc(*len);fread(b,1,*len,f);fclose(f);return b;}
int main(int argc,char**argv){
  void*e=dlopen("./libEGL.dylib",RTLD_NOW),*g=dlopen("./libGLESv2.dylib",RTLD_NOW);
  L(e,eglGetPlatformDisplayEXT)L(e,eglInitialize)L(e,eglChooseConfig)L(e,eglCreateContext)L(e,eglMakeCurrent)
  L(e,eglCreatePbufferSurface)L(e,eglBindAPI)L(e,eglGetError)
  L(g,glCreateShader)L(g,glShaderSource)L(g,glCompileShader)L(g,glGetShaderiv)L(g,glGetShaderInfoLog)L(g,glGetString)
  L(g,glGetIntegerv)L(g,glCreateProgram)L(g,glAttachShader)L(g,glLinkProgram)L(g,glGetProgramiv)L(g,glGetProgramInfoLog)
  L(g,glGenBuffers)L(g,glBindBuffer)L(g,glBufferData)L(g,glBindBufferBase)L(g,glUseProgram)L(g,glDispatchCompute)L(g,glMemoryBarrier)
  L(g,glMapBufferRange)L(g,glUnmapBuffer)L(g,glGetUniformLocation)L(g,glUniform4ui)L(g,glUniform4f)L(g,glUniform1i)L(g,glGenTextures)
  L(g,glBindTexture)L(g,glTexStorage2D)L(g,glTexSubImage2D)L(g,glActiveTexture)L(g,glTexParameteri)L(g,glPixelStorei)L(g,glGetError)
  *(void**)&glUniform2ui_=dlsym(g,"glUniform2ui");
  I attrs[]={0x3203,0x3450,0x3209,0x3487,EGL_NONE};
  P d=eglGetPlatformDisplayEXT(0x3202,0,attrs); I ma,mi; eglInitialize(d,&ma,&mi);
  I ca[]={0x3040,0x40,0x3033,1,EGL_NONE}; P cfg; I n; eglChooseConfig(d,ca,&cfg,1,&n); eglBindAPI(0x30A0);
  I cx[]={0x3098,3,0x30FB,1,EGL_NONE}; P c=eglCreateContext(d,cfg,0,cx);
  I pa[]={0x3057,1,0x3056,1,EGL_NONE}; P s=eglCreatePbufferSurface(d,cfg,pa); eglMakeCurrent(d,s,s,c);
  const char*A=argv[1]; char path[512]; long len;
  snprintf(path,512,"%s/develop.comp",A); src=slurp(path,&len); src=realloc(src,len+1); src[len]=0;
  // assets, padded to vec4 as Catalog does
  snprintf(path,512,"%s/camera.bin",A); float*cam3=slurp(path,&len); long ncam=len/12; float*cam=malloc(ncam*16);
  for(long i=0;i<ncam;i++){cam[4*i]=cam3[3*i];cam[4*i+1]=cam3[3*i+1];cam[4*i+2]=cam3[3*i+2];cam[4*i+3]=0;}
  snprintf(path,512,"%s/colors.bin",A); float*col3=slurp(path,&len); long ncol=len/12; float*col=malloc(ncol*16);
  for(long i=0;i<ncol;i++){col[4*i]=col3[3*i];col[4*i+1]=col3[3*i+1];col[4*i+2]=col3[3*i+2];col[4*i+3]=0;}
  snprintf(path,512,"%s/tabs.bin",A); float*tabs=slurp(path,&len); U tb=buf(len,tabs);
  U cb=buf(ncam*16,cam);
  int bad=0;
  for(int a=2;a<argc;a++){
    unsigned char*f=slurp(argv[a],&len); int*hd=(int*)f; int cw=hd[0],ch=hd[1],w=hd[2],h=hd[3],look=hd[4];
    Params Pm; memset(&Pm,0,sizeof Pm); memcpy(&Pm,f+20,328);
    float kHalo[4],kBloom[4]; memcpy(kHalo,f+348,16); memcpy(kBloom,f+364,16);
    unsigned short*srcY=(unsigned short*)(f+380),*srcUV=srcY+cw*ch,*refY=srcUV+cw*ch/2,*refUV=refY+w*h,*metY=refUV+w*h/2,*metUV=metY+w*h;
    Pm.fw=w;Pm.fh=h;Pm.ox=0;Pm.oy=0;Pm.scale=1;Pm.sw=w;Pm.sh=h;Pm.bits=10;Pm.planar=0;Pm.swapUV=0;Pm.nv12=10;Pm.gainR=Pm.gainG=Pm.gainB=1;Pm.knee=1;
    W_=w;H_=h;
    U t[2]; glGenTextures(2,t);
    glBindTexture(0x0DE1,t[0]);glTexParameteri(0x0DE1,0x2801,0x2600);glTexParameteri(0x0DE1,0x2800,0x2600);glTexStorage2D(0x0DE1,1,0x8234,cw,ch);
    glPixelStorei(0x0CF5,1);glTexSubImage2D(0x0DE1,0,0,0,cw,ch,0x8D94,0x1403,srcY);
    glBindTexture(0x0DE1,t[1]);glTexParameteri(0x0DE1,0x2801,0x2600);glTexParameteri(0x0DE1,0x2800,0x2600);glTexStorage2D(0x0DE1,1,0x823A,cw/2,ch/2);
    glTexSubImage2D(0x0DE1,0,0,0,cw/2,ch/2,0x8228,0x1403,srcUV);
    U pb=buf(sizeof Pm,&Pm), lb=buf(33L*33*33*16,col+(long)look*33*33*33*4), img=buf((long)w*h*8,0), light=buf((long)w*h*8,0); turned=buf((long)w*h*8,0);
    U grid=buf(16L*Pm.gw*Pm.gh,0);
    // Develop.kt develop()
    glBindBufferBase(SSBO,0,pb);glBindBufferBase(SSBO,1,cb);glBindBufferBase(SSBO,2,lb);glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,4,light);glBindBufferBase(SSBO,5,tb);
    U gp=get("#define K_grade");
    for(int u=0;u<3;u++){glActiveTexture(0x84C0+u);glBindTexture(0x0DE1,t[u<2?u:1]);}
    glUniform1i(glGetUniformLocation(gp,"Yt"),0);glUniform1i(glGetUniformLocation(gp,"UVt"),1);glUniform1i(glGetUniformLocation(gp,"Vt"),2);
    glDispatchCompute((w+15)/16,(h+15)/16,1);glMemoryBarrier(0xFFFFFFFF);
    if(Pm.depth){
      glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,6,grid);
      run("gridMoments",Pm.gw,Pm.gh);
      float H=Pm.gh;
      float k1[4]={decay(H*.005f),decay(H*.005f),decay(H*.0304f),0},k2[4]={0,decay(H*.030f),0,0},k3[4]={0,0,0,decay(H*.08f)};
      lines(grid,1,Pm.gw,1,Pm.gw,Pm.gh,k1);lines(grid,1,Pm.gh,Pm.gw,1,Pm.gw,k1);
      lines(grid,1,Pm.gw,1,Pm.gw,Pm.gh,k2);lines(grid,1,Pm.gh,Pm.gw,1,Pm.gw,k2);
      run("gridHaze",Pm.gw,Pm.gh);
      lines(grid,1,Pm.gw,1,Pm.gw,Pm.gh,k3);lines(grid,1,Pm.gh,Pm.gw,1,Pm.gw,k3);
      glBindBufferBase(SSBO,6,grid);
      run("localContrast",w,h);
    }
    glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,4,light);
    if(Pm.bloom){run("bloomSource",w,h);blur(light,kBloom);glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,4,light);run("bloomApply",w,h);}
    if(Pm.film){if(Pm.bloom||Pm.depth)run("scene",w,h); if(Pm.halo||Pm.crisp)blur(light,kHalo);}
    glBindBufferBase(SSBO,0,pb);glBindBufferBase(SSBO,3,img);glBindBufferBase(SSBO,4,light);glBindBufferBase(SSBO,5,tb);
    long ob=(long)w*h*3; U out=buf(ob,0); glBindBufferBase(SSBO,7,out);
    if(Pm.hdrOutput==3)run("finish",cw/2,ch/2);else run("finish",w/2,h/2);
    unsigned short*m=map(out,ob);
    long worstC=0,worstM=0,offC=0,hist[8]={0};
    for(long i=0;i<(long)w*h*3/2;i++){
      unsigned short r=i<(long)w*h?refY[i]:refUV[i-(long)w*h], mt=i<(long)w*h?metY[i]:metUV[i-(long)w*h];
      long dc=labs((long)(m[i]>>6)-(r>>6)), dm=labs((long)(m[i]>>6)-(mt>>6));
      if(dc>worstC)worstC=dc; if(dm>worstM)worstM=dm; offC+=dc>1; hist[dc<7?dc:7]++;
    }
    unmap();
    printf("%-60s vs CPU max %ld (>1: %.4f %%)  vs Metal max %ld   [0:%ld 1:%ld 2:%ld 3+:%ld]\n",argv[a],worstC,100.*offC/((long)w*h*3/2),worstM,hist[0],hist[1],hist[2],hist[3]+hist[4]+hist[5]+hist[6]+hist[7]);
    bad+=worstC>3;
  }
  printf(bad?"%d FAILED\n":"all within 3 code values\n",bad); fflush(stdout); _exit(bad);
}
