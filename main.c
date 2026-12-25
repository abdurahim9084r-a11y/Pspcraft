#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>

PSP_MODULE_INFO("Pspcraft", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);

#define W 32
#define H 20
#define D 32
#define MAXV 60000
typedef struct { unsigned int c; float x, y, z; } V;
static unsigned int __attribute__((aligned(16))) list[262144];
static V __attribute__((aligned(16))) mesh[MAXV];
static unsigned char w[W][H][D];
static int nv;

static int get(int x,int y,int z){ return x<0||y<0||z<0||x>=W||y>=H||z>=D ? 0 : w[x][y][z]; }
static void set(int x,int y,int z,int v){ if(x>=0&&y>=0&&z>=0&&x<W&&y<H&&z<D) w[x][y][z]=v; }

static const int isl[5][4]={{16,6,16,6},{6,8,7,4},{26,5,8,4},{25,9,25,4},{7,4,25,4}};
static void gen(void){
  for(int i=0;i<5;i++){
    int cx=isl[i][0],cy=isl[i][1],cz=isl[i][2],r=isl[i][3];
    for(int x=-r;x<=r;x++) for(int z=-r;z<=r;z++){
      float d=sqrtf(x*x+z*z); if(d>r) continue;
      for(int k=0;k<=(int)(r-d)+1;k++) set(cx+x,cy-k,cz+z,k==0?1:k<3?2:3);
    }
  }
}

/* colors are ABGR */
static const int col[5][3]={{0,0,0},{95,211,180},{233,138,122},{143,132,196},{255,214,107}};
static const int nrm[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
static const int sh[6]={80,65,100,45,90,70};
static const int q[6][4][3]={
 {{1,0,0},{1,1,0},{1,1,1},{1,0,1}},{{0,0,1},{0,1,1},{0,1,0},{0,0,0}},
 {{0,1,1},{1,1,1},{1,1,0},{0,1,0}},{{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
 {{1,0,1},{1,1,1},{0,1,1},{0,0,1}},{{0,0,0},{0,1,0},{1,1,0},{1,0,0}}};
static const int tri[6]={0,1,2,0,2,3};

static void build(void){
  nv=0;
  for(int x=0;x<W;x++) for(int y=0;y<H;y++) for(int z=0;z<D;z++){
    int t=w[x][y][z]; if(!t) continue;
    for(int f=0;f<6;f++){
      if(get(x+nrm[f][0],y+nrm[f][1],z+nrm[f][2]) || nv+6>MAXV) continue;
      int s=sh[f]-((x+z)&1)*5;
      unsigned int c=0xff000000u|(col[t][2]*s/100<<16)|(col[t][1]*s/100<<8)|(col[t][0]*s/100);
      for(int i=0;i<6;i++){
        const int *p=q[f][tri[i]];
        mesh[nv++]=(V){c,x+p[0],y+p[1],z+p[2]};
      }
    }
  }
  sceKernelDcacheWritebackAll();
}

static float px=16.5f,py=10,pz=16.5f,vy,yaw,pitch=-0.3f;
static int hit(void){
  for(int x=floorf(px-.3f);x<=(int)floorf(px+.3f);x++)
  for(int y=floorf(py);y<=(int)floorf(py+1.7f);y++)
  for(int z=floorf(pz-.3f);z<=(int)floorf(pz+.3f);z++) if(get(x,y,z)) return 1;
  return 0;
}
static int move(float *a,float d){ *a+=d; if(hit()){ *a-=d; return 1; } return 0; }

static void act(int place,int type){
  float dx=-sinf(yaw)*cosf(pitch), dy=sinf(pitch), dz=-cosf(yaw)*cosf(pitch);
  int lx=-99,ly=0,lz=0;
  for(float t=0;t<6;t+=.05f){
    int x=floorf(px+dx*t),y=floorf(py+1.55f+dy*t),z=floorf(pz+dz*t);
    if(get(x,y,z)){
      if(!place) set(x,y,z,0);
      else if(lx!=-99){ set(lx,ly,lz,type); if(hit()) set(lx,ly,lz,0); }
      build(); return;
    }
    lx=x; ly=y; lz=z;
  }
  if(place){ /* bridge */
    int x=floorf(px-sinf(yaw)*.9f),y=floorf(py-.1f),z=floorf(pz-cosf(yaw)*.9f);
    if(!get(x,y,z)){ set(x,y,z,type); if(hit()) set(x,y,z,0); build(); }
  }
}

static int running=1;
static int exit_cb(int a,int b,void *c){ running=0; return 0; }
static int cb_thread(SceSize s,void *a){
  sceKernelRegisterExitCallback(sceKernelCreateCallback("exit",exit_cb,NULL));
  sceKernelSleepThreadCB(); return 0;
}

int main(void){
  int th=sceKernelCreateThread("cb",cb_thread,0x11,0xFA0,0,0);
  if(th>=0) sceKernelStartThread(th,0,0);
  gen(); build();
  pspDebugScreenInitEx(NULL,PSP_DISPLAY_PIXEL_FORMAT_8888,0);
  sceGuInit();
  sceGuStart(GU_DIRECT,list);
  sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);
  sceGuDispBuffer(480,272,(void*)0x88000,512);
  sceGuDepthBuffer((void*)0x110000,512);
  sceGuOffset(2048-240,2048-136); sceGuViewport(2048,2048,480,272);
  sceGuDepthRange(65535,0); sceGuDepthFunc(GU_GEQUAL);
  sceGuScissor(0,0,480,272);
  sceGuEnable(GU_SCISSOR_TEST); sceGuEnable(GU_DEPTH_TEST); sceGuEnable(GU_CLIP_PLANES);
  sceGuFinish(); sceGuSync(0,0);
  sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
  sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

  int got=0,type=1,old=0,taken[4]={0},draw=0;
  int screen=0,sel=0,speed=2,evening=0;
  float spin=0;
  while(running){
    SceCtrlData p; sceCtrlReadBufferPositive(&p,1);
    int press=p.Buttons&~old; old=p.Buttons;
    if(screen==2 && (press&PSP_CTRL_START)){ screen=0; sel=0; press=0; }
    if(screen!=2){
      if(press&PSP_CTRL_UP) sel=(sel+2)%3;
      if(press&PSP_CTRL_DOWN) sel=(sel+1)%3;
      int ok=press&PSP_CTRL_CROSS, side=press&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT);
      if(screen==0){
        if(ok && sel==0){ screen=2; old=p.Buttons; }
        else if(ok && sel==1){ screen=1; sel=0; }
        else if(ok) running=0;
      } else {
        if(sel==0 && (ok||side)) speed=speed%3+1;
        if(sel==1 && (ok||side)) evening=!evening;
        if((sel==2 && ok) || (press&PSP_CTRL_CIRCLE)){ screen=0; sel=1; }
      }
      spin+=.004f;
    }
    if(screen==2){
    float ax=(p.Lx-128)/128.f, az=(p.Ly-128)/128.f;
    if(fabsf(ax)<.25f) ax=0;
    if(fabsf(az)<.25f) az=0;
    if(p.Buttons&PSP_CTRL_SQUARE) yaw+=.025f*speed;
    if(p.Buttons&PSP_CTRL_CIRCLE) yaw-=.025f*speed;
    if(p.Buttons&PSP_CTRL_TRIANGLE && pitch<1.5f) pitch+=.02f*speed;
    if(p.Buttons&PSP_CTRL_CROSS && pitch>-1.5f) pitch-=.02f*speed;
    if(press&PSP_CTRL_LTRIGGER) act(0,type);
    if(press&PSP_CTRL_RTRIGGER) act(1,type);
    if(press&PSP_CTRL_RIGHT) type=type%4+1;
    float s=sinf(yaw),c=cosf(yaw);
    move(&px,(ax*c+az*s)*.08f); move(&pz,(az*c-ax*s)*.08f);
    vy-=.0065f;
    if(move(&py,vy)){ int ground=vy<0; vy=0; if(ground&&(p.Buttons&PSP_CTRL_UP)) vy=.14f; }
    if(py<-10){ px=16.5f; py=10; pz=16.5f; vy=0; }
    for(int i=0;i<4;i++){
      float x=isl[i+1][0]+.5f-px,y=isl[i+1][1]+1-py,z=isl[i+1][2]+.5f-pz;
      if(!taken[i] && x*x+y*y+z*z<3){ taken[i]=1; got++; }
    }
    }

    sceGuStart(GU_DIRECT,list);
    sceGuClearColor(evening?0xff8ca6f0:0xff863f4b); sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity(); sceGumPerspective(70,480.f/272.f,.2f,80);
    sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity();
    float cp=pitch,cyaw=yaw,ex=px,ey=py+1.55f,ez=pz;
    if(screen!=2){ cp=-.35f; cyaw=spin; ex=16+sinf(spin)*28; ey=18; ez=16+cosf(spin)*28; }
    sceGumRotateX(-cp); sceGumRotateY(-cyaw);
    ScePspFVector3 eye={-ex,-ey,-ez}; sceGumTranslate(&eye);
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    for(int i=0;i<nv;i+=30000)
      sceGumDrawArray(GU_TRIANGLES,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,
        nv-i>30000?30000:nv-i,0,mesh+i);
    /* crystals: small points above islands */
    V *g=(V*)sceGuGetMemory(4*6*sizeof(V)); int n=0;
    for(int i=0;i<4;i++){
      if(taken[i]) continue;
      float x=isl[i+1][0]+.5f,y=isl[i+1][1]+2,z=isl[i+1][2]+.5f;
      float o[6][3]={{0,.6f,0},{-.4f,0,0},{.4f,0,0},{0,-.6f,0},{.4f,0,0},{-.4f,0,0}};
      for(int k=0;k<6;k++) g[n++]=(V){0xfffff38f,x+o[k][0],y+o[k][1],z+o[k][2]};
    }
    if(n) sceGumDrawArray(GU_TRIANGLES,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,n,0,g);
    sceGuFinish(); sceGuSync(0,0);

    pspDebugScreenSetOffset(draw);
    pspDebugScreenSetXY(0,0);
    if(screen==2){
    if(got<4) pspDebugScreenPrintf("Crystals %d/4  Block %d",got,type);
    else pspDebugScreenPrintf("You win!");
    pspDebugScreenSetXY(33,16); pspDebugScreenPrintf("+");
    } else {
      const char *m[2][3]={{"Play","Settings","Exit"},{"Look speed","Sky","Back"}};
      pspDebugScreenSetXY(26,6); pspDebugScreenPrintf("PSPCRAFT");
      for(int i=0;i<3;i++){
        pspDebugScreenSetXY(22,14+i*3);
        pspDebugScreenPrintf("%c %s",i==sel?'>':' ',m[screen][i]);
        if(screen==1 && i==0) pspDebugScreenPrintf(": %d",speed);
        if(screen==1 && i==1) pspDebugScreenPrintf(": %s",evening?"evening":"dusk");
      }
    }
    sceDisplayWaitVblankStart();
    draw=(int)sceGuSwapBuffers();
  }
  sceGuTerm(); sceKernelExitGame(); return 0;
}
