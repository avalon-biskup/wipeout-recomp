// PIC, PIT, keyboard controller, VGA registers, port dispatch
#include "rt.h"
#include "port.h"
static u8 imr[2], irr[2], isr[2], rdisr[2];
void raise_irq(int n){ irr[n>>3]|=1<<(n&7); budget=0; }
int irq_busy(int n){ int k=n>>3,b=n&7; return isr[k]>>b&1||((irr[k]&~imr[k])>>b&1); } // raised or being handled
int pic_next(void){
    for(int n=0;n<16;n++){ int k=n>>3,b=n&7; if(k&&((imr[0]&4)||(isr[0]&7)))continue;
        if((irr[k]&~imr[k])>>b&1){ if(isr[k]&((2<<b)-1))return -1; irr[k]&=~(1<<b); isr[k]|=1<<b; return n; }
        if(!k&&b==7)continue; }
    return -1;
}
static void pic_out(int k,int port1,u8 v){
    if(port1){ imr[k]=v; return; }
    if((v&0x18)==0x08){ if(v&2) rdisr[k]=v&1; return; }
    if(v&0x10) return;
    if((v&0xe0)==0x20) isr[k]&=isr[k]-1; else if((v&0xe0)==0x60) isr[k]&=~(1<<(v&7));
}
// PIT
#define PITHZ 1193182.0
static struct { u32 reload; u8 rw, lo, wstate, rstate, mode; int latched; u16 latch; u64 start; } pit[3];
static u64 pit_next; 
static u64 per(int ch){ return (u64)(pit[ch].reload*1e9/PITHZ); }
u64 pit_ns(void){ return per(0); }
static u16 pit_count(int ch){ u64 t=(u64)((now_ns()-pit[ch].start)*(PITHZ/1e9)); u32 r=pit[ch].reload; u32 d=pit[ch].mode==3?(t*2)%r:t%r; return (u16)(r-d); }
static void pit_out(u32 p,u8 v){
    if(p==3){ int ch=v>>6; if(ch==3)return; if(!(v&0x30)){pit[ch].latch=pit_count(ch);pit[ch].latched=1;pit[ch].rstate=0;return;}
        pit[ch].rw=v>>4&3; pit[ch].mode=v>>1&7; if(pit[ch].mode>5)pit[ch].mode-=4; pit[ch].wstate=pit[ch].rstate=0; return; }
    u32 val; if(pit[p].rw==1) val=v; else if(pit[p].rw==2) val=v<<8; else { if(!pit[p].wstate){pit[p].lo=v;pit[p].wstate=1;return;} pit[p].wstate=0; val=pit[p].lo|v<<8; }
    u32 old=pit[p].reload; pit[p].reload=val?val:65536; pit[p].start=now_ns(); 
    if(p==0){ if(old!=pit[p].reload) LOG("PIT0 %.2f Hz\n",PITHZ/pit[0].reload); pit_next=now_ns()+per(0); }
}
static u8 pit_in(u32 p){ u16 v=pit[p].latched?pit[p].latch:pit_count(p); if(pit[p].rw==1){pit[p].latched=0;return v;} if(pit[p].rw==2){pit[p].latched=0;return v>>8;}
    if(!pit[p].rstate){pit[p].rstate=1;if(!pit[p].latched){pit[p].latch=v;pit[p].latched=1;}return pit[p].latch;} pit[p].rstate=0;pit[p].latched=0;return pit[p].latch>>8; }
// keyboard
static u8 kq[256]; static u8 kh,kt,kcur,kfull; static u8 p61; 
void kbd_push(u8 code){ kq[kt++]=code; }
static void kbd_tick(void){ if(!kfull&&kh!=kt&&!(irr[0]&2)&&!(isr[0]&2)){ kcur=kq[kh++]; kfull=1; raise_irq(1); } }
static u16 bq[32]; static int bh,bt; static const char asc[]="\0\x1b""1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
void kbd_bios_irq(void){ u8 s=kcur; kfull=0; if(s<0x80&&s!=0x2a&&s!=0x36&&s!=0x1d&&s!=0x38){ bq[bt++&31]=s<<8|(s<sizeof asc-1?asc[s]:0); } }
int kbd_bios_get(int rm){ if(bh==bt)return -1; int v=bq[bh&31]; if(rm)bh++; return v; }
// VGA
u8 vga_dac[768]; int vga_start, vga_mode=3; static u8 dw,dwc,dr,drc,dmask=0xff,crtc_i,crtc[64],seq_i,seq[8],gc_i,gc[16]; 
static u8 st1(void){ u64 t=now_ns()%14268000ull; u8 v=0; if(t<850000)v|=9; else if(t%31778<6000)v|=1; return v; }
static u32 in8(u32 p){
    if(p>=0x220&&p<0x230) return sb_in(p);
    if(p<0x10||(p>=0x80&&p<0x90)) return dma_in(p);
    switch(p){
    case 0x20: case 0xa0: return rdisr[p>>7]?isr[p>>7]:irr[p>>7];
    case 0x21: return imr[0]; case 0xa1: return imr[1];
    case 0x40: case 0x41: case 0x42: return pit_in(p-0x40);
    case 0x60: kfull=0; return kcur;
    case 0x61: p61^=0x10; return p61; case 0x64: return kfull|0x14;
    case 0x3c7: return 0; case 0x3c8: return dw; case 0x3c9: { u8 v=vga_dac[dr*3+drc]; if(++drc==3){drc=0;dr++;} return v; }
    case 0x3c5: return seq[seq_i&7]; case 0x3cf: return gc[gc_i&15]; case 0x3d4: return crtc_i; case 0x3d5: return crtc[crtc_i&63]; case 0x3da: return st1(); case 0x3cc: return 0x63;
    case 0x201: return 0xff;
    }
    return 0xff;
}
static void out8(u32 p,u8 v){
    if(p>=0x220&&p<0x230){ sb_out(p,v); return; }
    if(p<0x10||(p>=0x80&&p<0x90)){ dma_out(p,v); return; }
    switch(p){
    case 0x20: case 0x21: pic_out(0,p&1,v); break; case 0xa0: case 0xa1: pic_out(1,p&1,v); break;
    case 0x40: case 0x41: case 0x42: case 0x43: pit_out(p-0x40,v); break;
    case 0x61: p61=v; break;
    case 0x3c6: dmask=v; break; case 0x3c7: dr=v;drc=0; break; case 0x3c8: dw=v;dwc=0; break; case 0x3c9: vga_dac[dw*3+dwc]=v&63; if(++dwc==3){dwc=0;dw++;} break;
    case 0x3c4: seq_i=v; break; case 0x3c5: seq[seq_i&7]=v; LOG("SEQ[%x]=%x\n",seq_i,v); break; case 0x3ce: gc_i=v; break; case 0x3cf: gc[gc_i&15]=v; break;
    case 0x3d4: crtc_i=v; break; case 0x3d5: crtc[crtc_i&63]=v; if(crtc_i==0xd||crtc_i==0xc) vga_start=(crtc[0xc]<<8|crtc[0xd]); else LOG("CRTC[%x]=%x\n",crtc_i,v); break;
    default: { static u8 seen[65536]; if(!seen[p&0xffff]++) LOG("out %x <- %x\n",p,v); }
    }
}
u32 io_in(u32 p,int sz){ u32 v=in8(p); if(sz>=2)v|=in8(p+1)<<8; return v; }
void io_out(u32 p,u32 v,int sz){ out8(p,v); if(sz>=2)out8(p+1,v>>8); }
void hw_init(void){ for(int i=0;i<3;i++){pit[i].reload=65536;pit[i].rw=3;pit[i].mode=3;pit[i].start=now_ns();} pit_next=now_ns()+per(0); memset(imr,0,2);memset(irr,0,2);memset(isr,0,2); kh=kt=kfull=0; bh=bt=0; memset(vga_dac,0,sizeof vga_dac); vga_start=0; vga_mode=3; memset(crtc,0,sizeof crtc); memset(seq,0,sizeof seq); }
void hw_stop(void){ snd_stop(); cd_stop(); }
u32 irq0_count, flips;
void hw_tick(u64 t){
    if(t>=pit_next){ irq0_count++; raise_irq(0); pit_next+=per(0); if(t>pit_next+50000000ull) pit_next=t+per(0); }
    kbd_tick(); snd_tick(t); vid_tick(t);
}

// ---- frame pacing. Race logic runs in the 30 Hz timer interrupt. Each tick gives two frames (gfx.c): the in-between one
// is shown shortly after the tick, the real one 1/60 s later.
static u64 tick_t; static int pmode; static u64 race_t;
int pace_racing(void){ return now_ns()-race_t<150000000ull; }
void pace_ghost(void){ tick_t=race_t=now_ns(); pmode=1; }
void pace_single(void){ tick_t=race_t=now_ns(); pmode=3; }
void pace_real(void){ race_t=now_ns(); pmode=2; }
static void until(u64 t){ u64 n; while((n=now_ns())<t){ if(t-n>1500000) nap_us(500); else if(t-n>200000) nap_us(50); budget=0; poll(); } }
void pace_present(void){
    if(pmode==1||pmode==3) until(tick_t+5000000ull); else if(pmode==2) until(tick_t+5000000ull+16666667ull);
    pmode=0; flips++; vid_present(); }
void pace_idle(void){ nap_us(200); budget=0; poll(); }   // race loop waiting for the next tick
// The game's page flip. Outside races rendering free-runs, so wait for the next timer tick before showing each frame.
void hook_flip(void){
    gfx_flip(); if(pace_racing())return;
    static u32 last; u64 lim=now_ns()+36000000ull;
    while(irq0_count==last&&now_ns()<lim){ nap_us(300); budget=0; poll(); }
    last=irq0_count;
}
