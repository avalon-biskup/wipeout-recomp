// Sound Blaster Pro DSP + 8237 DMA emulation, mixed with CD audio into one SDL stream
#include "rt.h"
#include <math.h>
#include <SDL3/SDL.h>
#define SBIRQ 5
#define SBDMA 1
static struct { u16 base, cnt, cur, rem; u8 page, mode, masked, tc; } d[4]; static u8 ff;
void dma_out(u32 p,u8 v){
    if(p<8){ int ch=p>>1; u16*b=p&1?&d[ch].cnt:&d[ch].base; *b=ff?(u16)((*b&255)|v<<8):(u16)((*b&0xff00)|v); if(p&1)d[ch].rem=*b;else d[ch].cur=*b; ff^=1; return; }
    switch(p){ case 0xa: d[v&3].masked=v>>2&1; break; case 0xb: d[v&3].mode=v; break; case 0xc: ff=0; break; case 0xd: ff=0; for(int i=0;i<4;i++)d[i].masked=1; break; case 0xe: for(int i=0;i<4;i++)d[i].masked=0; break; case 0xf: for(int i=0;i<4;i++)d[i].masked=v>>i&1; break;
    case 0x87: d[0].page=v; break; case 0x83: d[1].page=v; break; case 0x81: d[2].page=v; break; case 0x82: d[3].page=v; break; }
}
u8 dma_in(u32 p){ if(p<8){ int ch=p>>1; u16 v=p&1?d[ch].rem:d[ch].cur; u8 r=ff?v>>8:v; ff^=1; return r; } if(p==8){ u8 r=0; for(int i=0;i<4;i++){r|=d[i].tc<<i;d[i].tc=0;} return r; } return 0; }
static u8 out[64]; static int oh,ot; static u8 mixi,mix[256],cmd; static int need,got; static u8 arg[4]; static int resetp;
static int active,autoinit,left,block,silent,speaker; static double rate=11025; 
static void push(u8 v){ out[ot++&63]=v; }
static void start(int n,int ai){ left=n; block=n; autoinit=ai; active=1; silent=0; LOG("SB play n=%d auto=%d rate=%.0f stereo=%d dma=%x len=%x mode=%x\n",n,ai,rate,mix[0xe]>>1&1,d[SBDMA].page<<16|d[SBDMA].cur,d[SBDMA].rem,d[SBDMA].mode); }
static int nargs(u8 k){ switch(k){ case 0x10: case 0x40: case 0xe0: case 0xe4: case 0x38: return 1; case 0x14: case 0x24: case 0x48: case 0x80: case 0x41: case 0x42: case 0x74: case 0x75: case 0x76: case 0x77: case 0x16: case 0x17: return 2; } return k>=0xb0&&k<=0xcf?3:0; }
static int blk=0x800;
static void exec(void){
    int n=(arg[0]|arg[1]<<8)+1;
    switch(cmd){ case 0x40: rate=1000000.0/(256-arg[0]); break; case 0x41: rate=arg[0]<<8|arg[1]; break;
    case 0x48: blk=n; break; case 0x14: case 0x16: start(n,0); break; case 0x1c: case 0x90: start(blk,1); break; case 0x91: start(blk,0); break;
    case 0x80: start(n,0); silent=1; break; case 0xd0: active=0; break; case 0xd4: active=1; break; case 0xda: autoinit=0; break;
    case 0xd1: speaker=1; break; case 0xd3: speaker=0; break; case 0xd8: push(speaker?255:0); break;
    case 0xe0: push(~arg[0]); break; case 0xe1: push(3); push(2); break; case 0xe4: mix[0xff]=arg[0]; break; case 0xe8: push(mix[0xff]); break; case 0xf2: raise_irq(SBIRQ); break; case 0x10: break;
    default: if(cmd>=0xc0&&cmd<=0xcf){ n=(arg[1]|arg[2]<<8)+1; start(n,cmd>>2&1); } else LOG("DSP cmd %02x\n",cmd); }
}
u32 sb_in(u32 p){ switch(p&15){ case 5: return mixi==0x80?2:mixi==0x81?2:mixi==0x82?1:mix[mixi]; case 10: return oh!=ot?out[oh++&63]:0xaa; case 12: return 0x7f; case 14: return oh!=ot?0xff:0x7f; } return 0xff; }
void sb_out(u32 p,u8 v){ switch(p&15){
    case 4: mixi=v; break; case 5: if(!mixi)memset(mix,0,sizeof mix); mix[mixi]=v; break;
    case 6: if(resetp&&!v){ oh=ot=0; need=0; active=0; push(0xaa); } resetp=v&1; break;
    case 12: if(!need){ cmd=v; got=0; need=nargs(v); if(!need)exec(); } else { arg[got++]=v; if(!--need)exec(); } break; } }
static u32 fh,ft;
void snd_stop(void){ fh=ft; active=0; need=0; oh=ot=0; ff=0; blk=0x800; memset(d,0,sizeof d); memset(mix,0,sizeof mix); }
// The game's driver mixes in 32 bits and clips to 8 on the way out; remember what it clipped, by DMA address.
static s16 wide[65536];
void sb_wide(void){ // 179027: the driver is about to write the mixed block
    u32 n=r32(0x4c1798),src=r32(0x4c176c),dst=r32(0x4c1734); if(r16(0x4c17b0)&1)dst+=r32(0x4c1770); if(n>4096)return;
    for(u32 i=0;i<n*2;i++){ s32 v=(s32)r32(src+i*4); wide[(dst+i)&0xffff]=(s16)(v>1000?1000:v<-1000?-1000:v); } }
// Fetch one DMA byte as a signed sample. The driver swaps its two buffers on every interrupt, so one lost interrupt would
// leave it writing the buffer that is playing for good: no new block starts until the last interrupt has been handled.
#define IDLE 100000
static int sb_byte(void){
    if(!active||(left==block&&irq_busy(SBIRQ)))return IDLE; int v=0;
    if(!silent){ if(d[SBDMA].masked)return IDLE; u8 b=r8((u32)d[SBDMA].page<<16|d[SBDMA].cur); v=b-128; int w=wide[d[SBDMA].cur]; if((b==255&&w>127)||(b==0&&w<-128))v=w;
        d[SBDMA].cur++; if(d[SBDMA].rem--==0){ d[SBDMA].tc=1; if(d[SBDMA].mode&0x10){d[SBDMA].cur=d[SBDMA].base;d[SBDMA].rem=d[SBDMA].cnt;} else d[SBDMA].masked=1; } }
    if(--left<=0){ raise_irq(SBIRQ); if(autoinit)left=block; else active=0; }
    return v;
}
// Effects are fetched some 50 ms ahead, so that a hiccup of the Mac or a slow frame does not interrupt them
#define FQ 4096
#define AHEAD 1000
static float fq[FQ][2]; static u32 lost;
static void sb_pump(void){ int st=mix[0xe]>>1&1; while(ft-fh<AHEAD){ int l=sb_byte(),r; if(l==IDLE)return; r=l; if(st){ r=sb_byte(); if(r==IDLE)r=l; } fq[ft%FQ][0]=(float)l; fq[ft%FQ][1]=(float)r; ft++; } }
static float cubic(const float*p,float t){ float a=p[0],b=p[1],c=p[2],e=p[3]; return b+.5f*t*(c-a+t*(2*a-5*b+4*c-e+t*(3*(b-c)+e-a))); }
static s16 limit(float x){ float a=fabsf(x); if(a>24000){ a-=24000; a=24000+a/(1+a/8767); } return (s16)(x<0?-a:a); } // rounds off peaks rather than cutting them
static SDL_AudioStream*str; static u64 t0; static u64 made; static FILE*wav;
void snd_init(void){ 
    for(int i=0;i<4;i++)d[i].masked=1; mix[0x22]=0xff; mix[4]=0xff;
    SDL_AudioSpec sp={SDL_AUDIO_S16,2,44100}; str=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&sp,0,0); if(!str)WARN("audio: %s\n",SDL_GetError());
    static s16 z[44100/20*2]; if(str){SDL_PutAudioStreamData(str,z,sizeof z);SDL_ResumeAudioStreamDevice(str);} t0=now_ns();
    const char*w=getenv("WIPEOUT_AUDIO_DUMP"); if(w)wav=fopen(w,"wb");  // raw s16le stereo 44100
}
void snd_tick(u64 t){
    static s16 b[2048*2]; static double ph; u64 want=(u64)((t-t0)*(44100/1e9)); sb_pump(); if(want<made+88)return; 
    u64 n=want-made; made=want; if(n>2048)n=2048;
    memset(b,0,n*4); cd_render(b,(int)n); int st=mix[0xe]>>1&1; double step=rate/(st?2:1)/44100; static float h[2][4];
    for(u64 i=0;i<n;i++){
        for(ph+=step;ph>=1;ph-=1){ if(fh==ft)sb_pump(); int got=fh!=ft; if(!got&&active)lost++;
            for(int k=0;k<2;k++){ float*q=h[k]; q[0]=q[1];q[1]=q[2];q[2]=q[3]; q[3]=got?fq[fh%FQ][k]:q[3]*.995f; } if(got)fh++; }
        for(u64 k=0;k<2;k++) b[i*2+k]=limit((float)b[i*2+k]+cubic(h[k],(float)ph)*160); }
    sb_pump(); if(verbose){ static u32 last; if(lost!=last){ LOG("effects: %u samples late\n",lost-last); last=lost; } }
    if(wav)fwrite(b,4,n,wav);
    if(str){ int q=SDL_GetAudioStreamQueued(str); if(q>44100*4/5)return; if(q<44100*4/100){static s16 z[441*2*2];SDL_PutAudioStreamData(str,z,sizeof z);} SDL_PutAudioStreamData(str,b,(int)n*4); }
}
