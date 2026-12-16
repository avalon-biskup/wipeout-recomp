// Gamepad rumble: the recompiled game reports what happens to the player's ship, video.c feeds the motors.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "rt.h"
#define SHIPS r32(0x48b104)
#define PLAYER r32(0x480b64)
static struct{float lo,hi;u64 from,to;int fade;}fx[12]; static int nextfx; static u64 shield_until,zap_until; static int lg=-1;
static u32 me(void){ return SHIPS+PLAYER*0xd8; }
static void add(const char*why,float lo,float hi,u32 ms,int fade){
    u64 t=now_ns(); if(lg<0)lg=getenv("WIPEOUT_RUMBLE_LOG")!=0; if(lg)fprintf(stderr,"rumble %s %.2f %.2f %ums\n",why,lo,hi,ms);
    int k=nextfx++%12; fx[k].lo=lo;fx[k].hi=hi;fx[k].from=t;fx[k].to=t+ms*1000000ull;fx[k].fade=fade;
}
static u64 wall_t,ship_t;
// how hard: total speed of the ship, 0..1
static float speed(u32 s){ float x=(float)(s32)r32(s+0x44),y=(float)(s32)r32(s+0x48),z=(float)(s32)r32(s+0x4c); float v=sqrtf(x*x+y*y+z*z)/24000.f; return v>1?1:v; }
void rumble_wall(u32 ship){ if(ship!=me())return; u64 t=now_ns(); float v=speed(ship); int scrape=t-wall_t<250000000ull; wall_t=t; // first touch hits, staying on the wall grinds
    if(scrape)add("scrape",.15f+.25f*v,.2f+.3f*v,90,0); else add("wall",.4f+.6f*v,.25f+.45f*v,220,1); }
// a 3D sound: 0 = two ships touch (esi, edi), 7 = bump
void rumble_sfx3(void){ u32 ret=r32(c.r[ESP]);
    if(ret==0x12be8f&&(c.r[ESI]==me()||c.r[EDI]==me())){ u64 t=now_ns(); if(t-ship_t>120000000ull)add("ship",.7f,.5f,200,1); ship_t=t; }
    else if(ret==0x121c16)rumble_wall(c.r[ECX]); }
// a plain sound: the ones only the player's own actions make
void rumble_sfx(void){ switch(r32(c.r[ESP])){
    case 0x127801: case 0x127855: case 0x127950: case 0x12799d: add("fire",.35f,.75f,180,1); break;      // rocket, missile, shockwave, electrobolt
    case 0x127a53: add("turbo",.75f,.45f,550,1); break;
    case 0x12a685: add("mine drop",.15f,.35f,90,1); break;
    case 0x12a7c6: add("shield up",.2f,.3f,220,1); break; } }
// a weapon or mine has just hit ship n
void rumble_hit(u32 n){ if((n&0xff)!=PLAYER)return; int sh=(r8(me()+0xd)&0x40)!=0; if(sh)add("hit on shield",.45f,.3f,260,1); else add("hit",1.f,.9f,650,1); }
// once per game tick
void rumble_tick(void){ u32 s=me(); u64 t=now_ns(); u8 f=r8(s+0xd);
    if(f&0x40){ if(lg>0&&shield_until<t)fprintf(stderr,"rumble shield hum\n"); shield_until=t+120000000ull; }
    if(f&0x80)zap_until=t+120000000ull; }
void rumble_mix(float*lo,float*hi){ u64 t=now_ns(); float l=0,h=0;
    for(int i=0;i<12;i++)if(t<fx[i].to){ float k=fx[i].fade?(float)(fx[i].to-t)/(float)(fx[i].to-fx[i].from):1; k=fx[i].fade?.25f+.75f*k:1; if(fx[i].lo*k>l)l=fx[i].lo*k; if(fx[i].hi*k>h)h=fx[i].hi*k; }
    double s=(double)t/1e9;
    if(t<shield_until){ float a=.07f+.04f*(float)sin(s*9); if(a>l)l=a; if(a>h)h=a; }     // a soft, breathing hum
    if(t<zap_until){ float a=sin(s*47)>.2?.4f:.1f; if(a>h)h=a; }
    *lo=l>1?1:l; *hi=h>1?1:h; }
