// Modern renderer. The game still runs its own 3D engine and builds its ordering table; this file replaces the two ends:
//  - projection: every vertex is remembered in camera space, so polygons that cross the near plane can be clipped instead
//    of being thrown away, and vertices keep the sub-pixel position the 320x200 original rounded off;
//  - rasteriser: 8-bit paletted like the original, at 1x or 2x its resolution, with perspective-correct textures.
// It also lengthens the draw distance and renders the in-between frames that take a race from 30 to 60 fps.
#include "rt.h"
int gfx_scale=1, gfx_classic; u8 *gfx_front; int gfx_front_ok; u64 gfx_front_t; // gfx_front: last finished frame, ws_w*scale x 200*scale
#define LOWPOOL 0x3800000u          // guest memory for the bigger primitive buffers
static int native(void){ return !gfx_classic&&rf32(0x1b82e4)<=1&&rf32(0x1b82e8)<=1; } // F1-F3 reduced views keep the original path

// ---- vertices ---------------------------------------------------------------------------------------------------
typedef struct { u32 key; float x,y,z; u32 batch, older; } vert; // batch: projected together, i.e. part of the same model or track face
#define NV 262144
static vert *vs; static u32 nvs, *vmap, batch; static int vreset; static float camH=160,camX=160,camY=120;
#define NEARZ 24.f
static u32 kidx(u32 k){ return (k&2047)|(k>>16&2047)<<11; }
static int synthetic(u32 k){ return (s16)k>=2048; }
static void vnew(void){ if(!vs){ vs=calloc(NV,sizeof*vs); vmap=calloc(1<<22,4); } if(vreset){ vreset=0; nvs=0; } camH=(float)(s32)r32(0x4bcd78); camX=(float)(s32)r32(0x4bcd60); camY=(float)(s32)r32(0x4bcd70); }
static vert*vfind(u32 k){ if(!vs)return 0;
    if(synthetic(k)){ u32 id=(u32)(((s16)k-4096+4)>>3)+((u32)(((s16)(k>>16)-4096+4)>>3)<<10); return id<nvs?&vs[id]:0; }
    u32 i=vmap[kidx(k)]; return i<nvs&&vs[i].key==k?&vs[i]:0; }
// look a vertex up, forgiving the +-1 pixel nudges the track code applies to hide seams; batch 0 = any
static vert*vnear(u32 k,u32 b){ if(synthetic(k))return vfind(k); static const s8 d[5][2]={{0,0},{0,1},{0,-1},{1,0},{-1,0}}; s16 x=(s16)k,y=(s16)(k>>16);
    for(int i=0;i<5;i++) for(vert*v=vfind((u16)(x+d[i][0])|(u32)(u16)(y+d[i][1])<<16);v;v=v->older?&vs[v->older-1]:0) if(!b||v->batch==b)return v;
    return 0; }
static u32 vadd(float x,float y,float z,u32 key){ if(nvs>=NV)return key; u32 id=nvs++,older=0;
    if(key==~0u) key=(4096+(id&1023)*8)|(4096+(id>>10)*8)<<16; else { u32 o=vmap[kidx(key)]; older=o<id&&vs[o].key==key?o+1:0; vmap[kidx(key)]=id; }
    vs[id]=(vert){key,x,y,z,batch,older}; return key; }
static float rx,ry,rz; static s32 qx,qy,qz;     // last rotated vertex, unrounded
static void rotate(u32 m,s32 x,s32 y,s32 z,s32*o){
    float f[3]; for(u32 i=0;i<3;i++){ s32 a=(s16)r16(m+i*6),b=(s16)r16(m+i*6+2),d=(s16)r16(m+i*6+4),t=(s32)r32(m+0x14+i*4);
        o[i]=(s32)(((s64)a*x>>12)+((s64)b*y>>12)+((s64)d*z>>12))+t; f[i]=((float)a*(float)x+(float)b*(float)y+(float)d*(float)z)/4096.f+(float)t; }
    rx=f[0];ry=f[1];rz=f[2]; qx=o[0];qy=o[1];qz=o[2]; }
int gfx_rotate(void){ // 163dc0: eax=matrix ebx=vector ecx=out
    s32 o[3]; u32 v=c.r[EBX]; rotate(c.r[EAX],(s16)r16(v),(s16)r16(v+2),(s16)r16(v+4),o); for(u32 i=0;i<3;i++)w32(c.r[ECX]+i*4,(u32)o[i]); return 1; }
// the original's fixed-point projection, flags included
static u32 project(s32 x,s32 y,s32 z,u32*flags){
    u32 f=0; if(z<0)f|=0x40000; if(z>(s32)r32(0x4bcd4c))f|=0x400000; s32 n=(s32)r32(0x4bcd64),fz=(s32)r32(0x4bcd5c); if(z<n){z=n;f|=0x20000;} if(z>fz&&!native())z=fz;
    if(z<(s32)r32(0x4bcd68)||z>(s32)r32(0x4bcd6c))f|=0x1000;
    s64 h=(s32)r32(0x4bcd78); if(z==0)z=1; s64 sx=h*x/z+(s32)r32(0x4bcd60),sy=h*y/z+(s32)r32(0x4bcd70);
    if(sx<-1024){sx=-1024;f|=0x80004000;} if(sx>1023){sx=1023;f|=0x80004000;} if(sy<-1024){sy=-1024;f|=0x80002000;} if(sy>1023){sy=1023;f|=0x80002000;}
    if(x>32767||x<-32767)f|=0x81000000; if(y>32767||y<-32767)f|=0x80800000; *flags=f; return (u32)(u16)sx|(u32)(u16)sy<<16; }
int gfx_project(void){ // 163ecd: eax=&out ebx=&xyz ecx=&flags (sprites and effects come here directly)
    u32 p=c.r[EBX]; s32 x=(s32)r32(p),y=(s32)r32(p+4),z=(s32)r32(p+8); u32 f,k=project(x,y,z,&f); w32(c.r[EAX],k); w32(c.r[ECX],f);
    if(native()&&!(f&0x66000)){ vnew(); int same=x==qx&&y==qy&&z==qz; vadd(same?rx:(float)x,same?ry:(float)y,same?rz:(float)z,k); } return 1; }
// far track vertices, before the original squeezes them into 16 bits
static s32 fq[8][3]; static int nfq;
void gfx_farvert(void){ if(nfq<8){ fq[nfq][0]=(s32)r32(c.r[EAX]); fq[nfq][1]=(s32)r32(c.r[EDX]); fq[nfq][2]=(s32)r32(c.r[EBX]); nfq++; } }
int gfx_projectn(void){ // 162ba4: eax=vectors edx=&sxy ebx=&otz(u16) ecx=&flags(u16) [esp+4]=n
    u32 n=r32(c.r[ESP]+4),from=r32(c.r[ESP]); int nat=native(),far=from>=0x1489e8&&from<0x1492f4&&nfq==4&&n==4,track=from>=0x148968&&from<0x151db4; nfq=0; if(nat){ vnew(); batch++; }
    u8 behind[25]; u32 all=1;
    for(u32 i=0;i<n;i++){ u32 v=c.r[EAX]+i*8,f,k; s32 o[3];
        if(far&&nat) rotate(0x4bc9f4,fq[i][0],fq[i][1],fq[i][2],o); else rotate(0x4bc9f4,(s16)r16(v),(s16)r16(v+2),(s16)r16(v+4),o);
        k=project(o[0],o[1],o[2],&f); s32 z=o[2];
        if(nat){ int b=rz<NEARZ; if(i<25)behind[i]=(u8)b; if(!b)all=0;
            // track: every corner gets a key of its own. Pixel keys are ambiguous far away, where several corners share a pixel
            // and the +-1 nudges turn one into another, which twisted distant pieces of track
            if((f&0x66000)||track){ k=vadd(rx,ry,rz,~0u); if(f&0x60000)z=z<204?204:z; } else vadd(rx,ry,rz,k);
            f&=0x1000; if(z>24000)z=24000+(z-24000)/8; if(z>32764)z=32764; if(z<0)z=0; }
        w32(c.r[EDX]+i*4,k); w16(c.r[EBX]+i*2,(u16)z); w16(c.r[ECX]+i*2,(u16)((s32)f>>12)); }
    // whole pieces behind the camera are still dropped, as the original did
    if(nat&&n<=25){ u32 s=n==9?3:n==25?5:0; for(u32 i=0;i<n;i++){ int rej=(int)all; if(!rej&&s&&behind[i]){ rej=1; for(int dy=-1;dy<2;dy++)for(int dx=-1;dx<2;dx++){ int X=(int)(i%s)+dx,Y=(int)(i/s)+dy; if(X>=0&&Y>=0&&X<(int)s&&Y<(int)s&&!behind[(u32)Y*s+(u32)X])rej=0; } }
        if(rej) w16(c.r[ECX]+i*2,r16(c.r[ECX]+i*2)|0x60); } }
    return 1; }
int gfx_nclip(void){ // 15e51c: facing of the triangle eax,edx,ebx
    if(!native())return 0; vert*a=vfind(c.r[EAX]),*b=vfind(c.r[EDX]),*d=vfind(c.r[EBX]); if(!a||!b||!d)return 0;
    if(a->z<NEARZ&&b->z<NEARZ&&d->z<NEARZ){ c.r[EAX]=0; return 1; }
    double e=(double)a->x*((double)b->y*d->z-(double)b->z*d->y)-(double)a->y*((double)b->x*d->z-(double)b->z*d->x)+(double)a->z*((double)b->x*d->y-(double)b->y*d->x);
    c.r[EAX]=e>0?1u:e<0?~0u:0u; return 1; }

// ---- rasteriser -------------------------------------------------------------------------------------------------
typedef struct { float x,y,w,u,v; } pt;      // w=1/z, u and v already multiplied by it
static u8 *hi; static u8 *tgt; static int TW,TH,TK;
static void target(int k){ TK=k; TW=ws_w*k; TH=200*k; tgt=k==1?M+r32(0x1ddb14):hi; }
static void fill(const pt*p,int n,const u8*tex,int shade,int blend,u8 col){ // convex polygon in target pixels
    float y0=1e9f,y1=-1e9f; for(int i=0;i<n;i++){ if(p[i].y<y0)y0=p[i].y; if(p[i].y>y1)y1=p[i].y; } if(!(y1>=0&&y0<TH))return;
    float ov=blend?0.f:.55f; int ya=(int)ceilf(y0-.5f-ov),yb=(int)ceilf(y1-.5f+ov)-1; if(yb<ya&&y1-y0<1) yb=ya=(int)floorf((y0+y1)*.5f); if(ya<0)ya=0; if(yb>TH-1)yb=TH-1;
    const u8*st=M+0x1de734+((u32)shade<<8),*bt=M+0x1de734+(blend?(u32)(blend-1)<<8:0);
    for(int y=ya;y<=yb;y++){ float yc=(float)y+.5f; if(yc<y0)yc=y0; if(yc>y1)yc=y1; pt L,R; L.x=1e9f;R.x=-1e9f;
        for(int i=0;i<n;i++){ const pt*a=&p[i],*b=&p[i+1==n?0:i+1]; if((yc<a->y&&yc<b->y)||(yc>a->y&&yc>b->y))continue;
            float dy=b->y-a->y; pt q[2]; int m=1; if(fabsf(dy)<1e-6f){ q[0]=*a;q[1]=*b;m=2; } else { float t=(yc-a->y)/dy; q[0]=(pt){a->x+(b->x-a->x)*t,yc,a->w+(b->w-a->w)*t,a->u+(b->u-a->u)*t,a->v+(b->v-a->v)*t}; }
            for(int j=0;j<m;j++){ if(q[j].x<L.x)L=q[j]; if(q[j].x>R.x)R=q[j]; } }
        if(R.x<L.x)continue;
        int xa=(int)ceilf(fmaxf(L.x,-1e4f)-.5f-ov),xb=(int)ceilf(fminf(R.x,1e4f)-.5f+ov)-1; if(xb<xa&&!blend)xb=xa; if(xa<0)xa=0; if(xb>TW-1)xb=TW-1; if(xb<xa)continue;
        u8*d=tgt+y*TW;
        if(!tex){ if(!blend)memset(d+xa,col,(size_t)(xb-xa+1)); else for(int x=xa;x<=xb;x++)d[x]=bt[d[x]]; continue; }
        float w=R.x-L.x,iw=w>1e-6f?1/w:0, dw=(R.w-L.w)*iw,du=(R.u-L.u)*iw,dv=(R.v-L.v)*iw;
        for(int x=xa;x<=xb;x++){ float t=(float)x+.5f-L.x; if(t<0)t=0; if(t>w)t=w; float z=1/(L.w+dw*t); int u=(int)((L.u+du*t)*z),v=(int)((L.v+dv*t)*z); if((u|v)&~255){ u=u<0?0:u>255?255:u; v=v<0?0:v>255?255:v; }
            u8 s=tex[v<<8|u]; if(shade)d[x]=st[s]; else if(!blend)d[x]=s; else if(s)d[x]=blend==1?s:bt[d[x]]; }
    } }
// One quad: screen keys plus optional texture coordinates. Uses the real 3D positions when every corner is known.
static void quad(const u32*k,const float (*uv)[2],u8 nuv,const u8*tex,int shade,int blend,u8 col){
    vert*v[4]; int known=0,syn=0,f=0; (void)nuv; for(int i=0;i<4;i++) if(synthetic(k[i])){syn=1;if(f==i&&i<3)f++;}
    static const s8 d[5][2]={{0,0},{0,1},{0,-1},{1,0},{-1,0}}; // several vertices can share a pixel: insist on four that were projected together
    for(int n=0;n<5&&!known;n++){ u32 key=synthetic(k[f])?k[f]:(u16)((s16)k[f]+d[n][0])|(u32)(u16)((s16)(k[f]>>16)+d[n][1])<<16;
        for(vert*a=vfind(key);a&&!known;a=a->older?&vs[a->older-1]:0){ int good=1; for(int i=0;i<4&&good;i++){ v[i]=i==f?a:vnear(k[i],a->batch); good=v[i]!=0; } known=good; } }
    if(syn&&!known)return;
    pt q[10]; int n=0;
    if(known){ struct{float x,y,z,u,v;}in[4],a,b; for(int i=0;i<4;i++){ in[i].x=v[i]->x;in[i].y=v[i]->y;in[i].z=v[i]->z;in[i].u=uv?uv[i][0]:0;in[i].v=uv?uv[i][1]:0; }
        for(int i=0;i<4;i++){ a=in[i]; b=in[(i+1)&3]; int ia=a.z>=NEARZ,ib=b.z>=NEARZ;
            if(ia){ q[n++]=(pt){a.x*camH/a.z+camX,a.y*camH/a.z+camY,1/a.z,a.u,a.v}; }
            if(ia!=ib){ float t=(NEARZ-a.z)/(b.z-a.z); q[n++]=(pt){(a.x+(b.x-a.x)*t)*camH/NEARZ+camX,(a.y+(b.y-a.y)*t)*camH/NEARZ+camY,1/NEARZ,a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t}; } }
        if(n<3)return;
        for(int i=0;i<n;i++){ q[i].u*=q[i].w; q[i].v*=q[i].w; }
    } else { for(int i=0;i<4;i++) q[i]=(pt){(float)(s16)k[i],(float)(s16)(k[i]>>16),1,uv?uv[i][0]:0,uv?uv[i][1]:0}; n=4; 
        // flat screen-space shapes have inclusive corners in the original
        float x1=-1e9f,y1=-1e9f; for(int i=0;i<4;i++){ if(q[i].x>x1)x1=q[i].x; if(q[i].y>y1)y1=q[i].y; } for(int i=0;i<4;i++){ if(q[i].x==x1&&!uv)q[i].x+=1; if(q[i].y==y1&&!uv)q[i].y+=1.2f; } }
    for(int pass=gfx_scale>1?0:1;pass<2;pass++){ target(pass==0?gfx_scale:1); pt s[10]; for(int i=0;i<n;i++){ s[i]=q[i]; s[i].x=(q[i].x+(float)ws_off)*(float)TK; s[i].y=q[i].y*(200.f/240.f)*(float)TK; } fill(s,n,tex,shade,blend,col); } }
static const u8*page(u32 tp){ return M+0x234734+((u32)r8(0x3a420c+((r32(0x3a4208)&3)<<6)+(tp&31))<<16); }
int gfx_flat(void){ // 1672d5
    if(!native())return 0; u32 e=c.r[EDI]; u32 k[4]={r32(e+8),r32(e+0xc),r32(e+0x14),r32(e+0x10)}; quad(k,0,0,0,0,r8(e+6),r8(e+4)); return 1; }
int gfx_tex(void){ // 167456
    if(!native())return 0; u32 e=c.r[EDI]; static const u8 o[4]={8,0x10,0x20,0x18}; u32 k[4]; float uv[4][2],mu=-1,mv=-1,nu=999,nv=999;
    for(int i=0;i<4;i++){ k[i]=r32(e+o[i]); uv[i][0]=r8(e+o[i]+4); uv[i][1]=r8(e+o[i]+5); mu=fmaxf(mu,uv[i][0]);mv=fmaxf(mv,uv[i][1]);nu=fminf(nu,uv[i][0]);nv=fminf(nv,uv[i][1]); }
    int d3=1; for(int i=0;i<4;i++) if(!vnear(k[i],0))d3=0; if(d3)for(int i=0;i<4;i++){ if(uv[i][0]==mu&&mu>nu)uv[i][0]+=.98f; if(uv[i][1]==mv&&mv>nv)uv[i][1]+=.98f; if(mu==nu)uv[i][0]+=.5f; if(mv==nv)uv[i][1]+=.5f; }
    quad(k,(const float(*)[2])uv,1,page(r16(e+0x16)),r8(e+5),r8(e+6),0); return 1; }
static void sprite(int w,int h,int mode){ // 0 plain, 1 glyph: solid colour
    u32 e=c.r[EDI]; int x=(s16)r16(e+8)+ws_off,y=(s16)r16(e+0xa),u=r8(e+0xc),v=r8(e+0xd); const u8*tex=page(r16(e+0xe)); int col=r8(e+4),shade=r8(e+5),blend=r8(e+6);
    if(y<0){ v+=-y; h-=-y; y=0; } if(y>239)return; y=r16(0x1de52c+2*(u32)y);
    const u8*st=M+0x1de734+(shade?(u32)(shade-1)<<8:0),*bt=M+0x1de734+(blend>1?(u32)(blend-1)<<8:0);
    for(int pass=gfx_scale>1?0:1;pass<2;pass++){ target(pass==0?gfx_scale:1);
        for(int j=0;j<h*TK;j++){ int Y=y*TK+j; if(Y>=TH)break; u8*d=tgt+Y*TW; const u8*s=tex+(((v+j/TK)&255)<<8);
            for(int i=0;i<w*TK;i++){ int X=x*TK+i; if(X<0||X>=TW)continue; u8 t=s[(u+i/TK)&255]; if(!t)continue; d[X]=mode?(u8)col:shade?st[t]:blend>1?bt[d[X]]:t; } } } }
int gfx_sprite(void){ if(!native())return 0; sprite((int)(c.r[EBX]>>16),(int)(c.r[EBX]&0xffff),0); return 1; }   // 166cf5
int gfx_glyph(void){ if(!native())return 0; u32 e=c.r[EDI]; sprite(r16(e+0x10),r16(e+0x12),1); return 1; }        // 166c09
static int drawn;
void gfx_ot_begin(void){ // 1642ad: the ordering table is about to be drawn over whatever is in the back buffer (the backdrop)
    if(!native())return; if(!hi)hi=calloc(1,(size_t)(640*4*200*4)); if(gfx_scale>1){ const u8*s=M+r32(0x1ddb14); int k=gfx_scale;
        for(int y=0;y<200;y++){ u8*d=hi+y*k*ws_w*k; for(int x=0;x<ws_w;x++)memset(d+x*k,s[y*ws_w+x],(size_t)k); for(int j=1;j<k;j++)memcpy(d+j*ws_w*k,d,(size_t)(ws_w*k)); } } }
void gfx_ot_end(void){ // frame finished
    vreset=1; drawn=1; if(!native()){ gfx_front_ok=0; return; } if(!gfx_front)gfx_front=calloc(1,640*4*200*4);
    memcpy(gfx_front,gfx_scale>1?hi:M+r32(0x1ddb14),(size_t)(ws_w*gfx_scale*200*gfx_scale)); gfx_front_ok=1; gfx_front_t=now_ns(); pace_present(); }
void gfx_flip(void){ if(!drawn)gfx_front_ok=0; drawn=0; } // two page flips without a drawn frame: plain 2D picture

// ---- draw distance ----------------------------------------------------------------------------------------------
#define FARLIM 120000.0
static u8 seen[4096], listed[4096]; static u32 extsec[512]; static int next_;
static double dist(u32 s){ double x=(s32)r32(0x4820bc)+(double)(s32)r32(s+0xc),y=(s32)r32(0x4820c0)+(double)(s32)r32(s+0x10),z=(s32)r32(0x4820c4)+(double)(s32)r32(s+0x14); return sqrt(x*x+y*y+z*z); }
void f_1489e8(void); void f_11b46c(void);
static void call(void(*f)(void),u32 at){ c.r[4]-=4; w32(c.r[4],at); f(); if(c.eip!=at)badret(at); }
void gfx_track(int dir){ // esi=camera; the game's lists for this spot stop about 40000 units out: carry on along the track
    u32 save[8]; memcpy(save,c.r,32); next_=0;
    // roomier primitive buffers (two, for double buffering)
    for(u32 b=0;b<2;b++){ w32(0x3cb988+b*4,LOWPOOL+b*0x80000); w32(0x4aed30+b*4,LOWPOOL+0x100000+b*0x80000); w32(0x4b1038+b*4,LOWPOOL+0x200000+b*0x80000); w32(0x4b1040+b*4,LOWPOOL+0x300000+b*0x80000); }
    if(gfx_classic)return; u32 T=r32(0x480b68),base=r32(T+0x14),n=r32(T+8),P=r32(c.r[ESI]+4),lo,co; if(n>4096||P<base)return;
    if(dir==1)lo=0x24,co=0x60; else if(dir==2)lo=0x30,co=0x66; else if(dir==4)lo=0x48,co=0x72; else if(dir==8)lo=0x3c,co=0x6c; else lo=0x54,co=0x78;
    memset(seen,0,n); u32 end[256],beg[256]; int ne=0,nb=0;
    #define IDX(p) (((p)-base)/0x9c)
    #define OK(p) ((p)>=base&&(p)<base+n*0x9c&&((p)-base)%0x9c==0)
    for(u32 l=0;l<3;l++){ u32 a=r32(P+lo+l*4),m=r16(P+co+l*2); for(u32 j=0;j+1<m;j+=2){ u32 s=base+(u32)(s16)r16(a+2*j)*0x9c,k=r16(a+2*j+2),last=0; if(!OK(s))continue; if(nb<256)beg[nb++]=s;
        for(;k--&&OK(s);s=r32(s+8)){ seen[IDX(s)]=1; last=s; } if(last&&ne<256)end[ne++]=last; } }
    struct{u32 s,k;}run[64]; int nr=0;
    for(int i=0;i<ne&&nr<64;i++){ if(dist(end[i])<26000)continue; u32 s=r32(end[i]+8),first=s,k=0; for(;k<70&&OK(s)&&!seen[IDX(s)]&&dist(s)<FARLIM;k++,s=r32(s+8)){ seen[IDX(s)]=1; if(next_<512)extsec[next_++]=s; } if(k){run[nr].s=first;run[nr++].k=k;} }
    for(int i=0;i<nb&&nr<64;i++){ if(dist(beg[i])<26000)continue; u32 s=r32(beg[i]+4),first=0,k=0; for(;k<70&&OK(s)&&!seen[IDX(s)]&&dist(s)<FARLIM;k++,s=r32(s+4)){ seen[IDX(s)]=1; first=s; if(next_<512)extsec[next_++]=s; } if(k){run[nr].s=first;run[nr++].k=k;} }
    u32 cam=r32(c.r[ESI]); for(int i=0;i<nr;i++){ c.r[EAX]=run[i].s; c.r[EDX]=cam; c.r[EBX]=run[i].k; c.r[ECX]=(u32)dir; call(f_1489e8,0x11a5a7); memcpy(c.r,save,32); } }
void gfx_scenery(void){ // end of 11b46c (ebp-4 = ship, esi = section): scenery belonging to the stretches of track further out
    static int busy; if(busy||gfx_classic)return; u32 S=c.r[ESI],ship=r32(c.r[EBP]-4); u32 T=r32(0x480b68),base=r32(T+0x14),n=r32(T+8); if(n>4096||!OK(S))return;
    u32 fake=LOWPOOL+0x400000,list=fake+0x100,m=0,objs=r32(0x480af0); memset(listed,0,sizeof listed);
    for(u32 j=0;j<r16(S+0x20);j++){ u32 o=r16(r32(S+0x1c)+2*j); if(o<4096)listed[o]=1; }
    for(u32 i=0;i<n;i++){ u32 s=base+i*0x9c; if(dist(s)>FARLIM)continue; int vis=seen[i];
        for(u32 j=0;j<r16(s+0x20);j++){ u32 o=r16(r32(s+0x1c)+2*j); if(o>=4096||listed[o])continue; if(vis)listed[o]=1;
            u32 co=r32(r32(objs+o*4)+0x30); double x=(s32)r32(0x4820bc)+(double)(s32)r32(co+0x14),y=(s32)r32(0x4820c0)+(double)(s32)r32(co+0x18),z=(s32)r32(0x4820c4)+(double)(s32)r32(co+0x1c),d=sqrt(x*x+y*y+z*z);
            if(!vis||d>70000||d<22000)continue; listed[o]=1; w16(list+2*m++,(u16)o); } }
    if(!m)return; w32(fake+0x80+4,fake); w32(fake+0x1c,list); w16(fake+0x20,(u16)m);
    u32 save[8]; memcpy(save,c.r,32); busy=1; c.r[EAX]=ship; c.r[EDX]=fake+0x80; call(f_11b46c,0x11b5dd); busy=0; memcpy(c.r,save,32); }

// ---- 60 fps: the race logic ticks at 30 Hz; draw each tick twice, first half way from the previous one --------------
#define SNAP_LO 0x17a000u
int gfx_60=1; static int ghost; static u8*snap; static cpu_t snapc; int irq_hold;
typedef struct { int ok; u32 view; u8 vm[0x20],cam[0x50],ships[8*0xd8],obj[0x4c]; u32 w[20][4]; s32 wp[20][3]; } state; static state prev;
// the camera proper only holds a position; its rotation is in its parent
static u32 viewobj(void){ u32 p=r32(0x4820ec); return p>=SNAP_LO&&p<RAM_SIZE-0x100?p:0; }
static void grab(state*s){ s->ok=1; s->view=viewobj(); if(s->view)memcpy(s->vm,M+s->view,0x20); memcpy(s->cam,M+0x4820a8,0x50); memcpy(s->ships,M+r32(0x48b104),sizeof s->ships); memcpy(s->obj,M+0x48b150,sizeof s->obj);
    u32 t=r32(0x481fb4),o=r32(0x481fb0); for(u32 i=0;i<20;i++){ u32 e=t+i*0x44,ob=r32(o+(u32)r16(e+2)*8),co=ob&&ob<RAM_SIZE?r32(ob+0x30):0; s->w[i][0]=(s16)r16(e)>0&&co&&co<RAM_SIZE?r16(e+2)|(u32)r8(e+0x3e)<<16|1u<<31:0; s->w[i][1]=co; if(s->w[i][0])memcpy(s->wp[i],M+co+0x14,12); } }
static int mid32(u32 at,const u8*old){ s32 b=(s32)r32(at),a; memcpy(&a,old,4); s64 d=(s64)b-a; if(d>6000||d<-6000)return 0; w32(at,(u32)(b-(s32)(d/2))); return 1; }
static void mid16(u32 at,const u8*old){ s16 b=(s16)r16(at),a; memcpy(&a,old,2); w16(at,(u16)((a+b)/2)); }
static void ang(u32 at,const u8*old){ s16 b=(s16)r16(at),a; memcpy(&a,old,2); int d=((b-a+2048)&4095)-2048; w16(at,(u16)(b-d/2)); }
static int near3(u32 at,const u8*old){ for(u32 i=0;i<3;i++){ s32 b=(s32)r32(at+i*4),a; memcpy(&a,old+i*4,4); s64 d=(s64)b-a; if(d>6000||d<-6000)return 0; } return 1; }
static int lerp(void){ // returns 0 when the camera jumped: no in-between frame then
    if(!prev.ok||!near3(0x4820bc,prev.cam+0x14))return 0;
    for(u32 i=0;i<9;i++){ s16 a,b=(s16)r16(0x4820a8+i*2); memcpy(&a,prev.cam+i*2,2); if(abs(a-b)>2400)return 0; }
    u32 vw=viewobj(); if(vw!=prev.view)return 0;
    if(vw)for(u32 i=0;i<9;i++){ s16 a,b=(s16)r16(vw+i*2); memcpy(&a,prev.vm+i*2,2); if(abs(a-b)>2400)return 0; }
    // models hang off the live camera, of which 4820a8 is a copy: find it, and move both
    u32 sp=r32(0x48b104)+r32(0x480b64)*0xd8,so=r32(0x48b10c+(u32)(s16)r16(sp)*4),sc=so&&so<RAM_SIZE?r32(so+0x30):0,live=sc&&sc<RAM_SIZE?r32(sc+0x44):0; if(live>=RAM_SIZE||live<SNAP_LO||r32(live+0x14)!=r32(0x4820bc)||r32(live+0x1c)!=r32(0x4820c4))live=0;
    if(vw){ for(u32 i=0;i<9;i++)mid16(vw+i*2,prev.vm+i*2); for(u32 i=0;i<3;i++)mid32(vw+0x14+i*4,prev.vm+0x14+i*4); w16(vw+0x40,1); }
    for(u32 i=0;i<9;i++)mid16(0x4820a8+i*2,prev.cam+i*2); for(u32 i=0;i<3;i++)mid32(0x4820bc+i*4,prev.cam+0x14+i*4);
    w16(0x4820e8,1); if(live){ memcpy(M+live,M+0x4820a8,18); memcpy(M+live+0x14,M+0x4820bc,12); w16(live+0x40,1); } // and recompute what is cached from it
    u32 sh=r32(0x48b104); for(u32 i=0;i<8;i++){ u32 s=sh+i*0xd8; const u8*o=prev.ships+i*0xd8; if(!near3(s+0x34,o+0x34))continue; for(u32 j=0;j<3;j++){ mid32(s+0x34+j*4,o+0x34+j*4); ang(s+0x64+j*2,o+0x64+j*2); } }
    if(near3(0x48b158,prev.obj+8)) for(u32 j=0;j<3;j++){ mid32(0x48b158+j*4,prev.obj+8+j*4); ang(0x48b188+j*2,prev.obj+0x38+j*2); }
    state cur; grab(&cur); for(u32 i=0;i<20;i++) if(cur.w[i][0]&&cur.w[i][0]==prev.w[i][0]&&cur.w[i][1]==prev.w[i][1]&&near3(cur.w[i][1]+0x14,(u8*)prev.wp[i])){ for(u32 j=0;j<3;j++)mid32(cur.w[i][1]+0x14+j*4,(u8*)&prev.wp[i][j]); w16(cur.w[i][1]+0x40,1); }
    return 1; }
void gfx_ghost_begin(void){ // 131dcc: the render state for this tick has just been copied
    if(ghost==2){ ghost=0; pace_real(); grab(&prev); return; }
    u32 hp=dos_heap_top(),sz=hp-SNAP_LO; if(!gfx_60){ ghost=0; pace_single(); return; } static u32 cap; if(sz>cap){ cap=sz; snap=realloc(snap,cap); }
    memcpy(snap,M+SNAP_LO,sz); snapc=c; if(!lerp()){ ghost=0; pace_single(); grab(&prev); return; }
    ghost=1; irq_hold=1; pace_ghost(); }
int gfx_ghost_end(void){ // 131d65: back at the top of the race loop
    if(ghost!=1)return 0; u32 tr=c.ti; memcpy(M+SNAP_LO,snap,dos_heap_top()-SNAP_LO); c=snapc; c.ti=tr; irq_hold=0; ghost=2; return 1; }
void gfx_race_reset(void){ prev.ok=0; ghost=0; irq_hold=0; }

void test_track(void){ const char*e=getenv("WIPEOUT_TRACK"); if(e){ int t=atoi(e); static const u8 circ[16]={0,3,1,8,2,9,10,11,5,6,7,12,4,13,14,15}; if(t>0&&t<16){ w8(c.r[EBP]+0x17,(u8)t); w8(c.r[EBP]+0x16,circ[t]); } } }
