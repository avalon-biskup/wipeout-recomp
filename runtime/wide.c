// Widescreen. The game keeps thinking in its own 320x240 coordinates (so menus and the 3D projection stay centred);
// the clip box is widened symmetrically to [-off, 320+off) and x is shifted by +off just before rasterising.
#include "rt.h"
int ws_w=320, ws_off; static int sh; // sh = ws_off scaled to the F1-F3 reduced view
static int stretch;
void ws_init(void){ // after the guest image is loaded
    ws_off=(ws_w-320)/2; sh=ws_off;
    for(int y=0;y<240;y++) w32(0x1de164+y*4,(u32)(y*ws_w));   // scanline offsets
    wf32(0x1b3b4c,ws_w);                                      // full view width
    w32(0x1ddb0c,0x3e00000); w32(0x1ddb10,0x3e20000);         // back buffers (originals are 64000 bytes)
}
void ws_edge_tex(void){ c.r[EAX]=((c.r[EAX]+(u32)sh)&0xffff)|(((c.r[EAX]>>16)+(u32)sh)<<16); }
void ws_edge_flat(void){ W16(EAX,c.r[EAX]+(u32)sh); W16(EDX,c.r[EDX]+(u32)sh); }
void ws_frame(void){ // before drawing an ordering table: widen the clip boxes the game just set up
    if(!ws_off)return;
    w16(0x4b29b0,0); w16(0x4b29b4,(u16)(ws_w-1)); w16(0x4b29b8,(u16)(ws_w-1));
    if((s16)r16(0x4b29bc)==0){ int x1=(s16)r16(0x4b29c0); sh=(ws_off*(x1+1)+160)/320;
        w16(0x4b29bc,(u16)-sh); w16(0x4b29c0,(u16)(x1+sh)); w16(0x4b29c4,(u16)(x1+2*sh)); }
}
void ws_flat_quad(void){ // full-screen fades and backdrops are exactly 0..320: stretch them to the edges
    if(!ws_off)return; u32 p=c.r[EDI]+8; int lo=32767,hi=-32768; for(int i=0;i<4;i++){int x=(s16)r16(p+(u32)i*4); if(x<lo)lo=x; if(x>hi)hi=x;}
    if(lo==0&&hi>=319) for(u32 i=0;i<4;i++){ int x=(s16)r16(p+i*4); if(x==0)w16(p+i*4,(u16)-ws_off); else if(x>=319)w16(p+i*4,(u16)(x+ws_off)); }
}
void ws_hud_text(void){ // text position (eax=x): push the race HUD out to the screen edges
    if(!ws_off)return; u32 from=r32(c.r[ESP]);
    if(from>=0x125eec&&from<0x12642c){ int x=(s16)c.r[EAX]; if(x<130)c.r[EAX]-=(u32)ws_off; else if(x>200)c.r[EAX]+=(u32)ws_off; }
}
void ws_opened(const char*n){ // the dark menu backdrop may be stretched; real artwork keeps its shape
    const char*e=strrchr(n,'/'); e=e?e+1:n; if(!strstr(e,".PCX")||!strcmp(e,"FONT.PCX"))return; stretch=!strcmp(e,"MENUS.PCX")||!strcmp(e,"WIPEOUT1.PCX"); }
void ws_background(void){ // full-screen 320x200 picture
    u8*d=M+r32(0x1ddb0c),*s=M+r32(0x3aa918);
    for(int y=0;y<200;y++,d+=ws_w,s+=320){
        if(stretch) for(int x=0;x<ws_w;x++) d[x]=s[x*320/ws_w];
        else { memset(d,0,(size_t)ws_w); memcpy(d+ws_off,s,320); } }
}
