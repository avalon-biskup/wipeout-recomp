// CD-ROM drive backed by the user's BIN/CUE: MSCDEX device requests + Red Book audio streaming
#include "rt.h"
static FILE*bin; static struct { int lba, audio; } trk[100]; static int ntrk, leadout;
static int playing, paused, pos, end, startlba; static s16 sec[588*2]; static int secpos=588;
static u32 msf(int lba){ lba+=150; return (u32)((lba/4500)<<16|(lba/75%60)<<8|lba%75); }
static int unmsf(u32 v){ return (int)((v>>16&255)*60+(v>>8&255))*75+(int)(v&255)-150; }
static int track_at(int lba){ int t=1; for(int i=1;i<=ntrk;i++) if(lba>=trk[i].lba)t=i; return t; }
void cd_init(const char*b){
    char p[600]; snprintf(p,sizeof p,"%s",b); strcpy(strrchr(p,'.'),".cue"); bin=fopen(b,"rb"); FILE*f=fopen(p,"r"); if(!bin||!f){WARN("no CD image (%s)\n",b);return;}
    char l[300]; int n,mm,ss,ff; char ty[32]; while(fgets(l,sizeof l,f)){ char*q=l; while(*q==' '||*q=='\t')q++; if(sscanf(q,"TRACK %d %31s",&n,ty)==2&&n<99){ntrk=n;trk[n].audio=!strcmp(ty,"AUDIO");} else if(sscanf(q,"INDEX %d %d:%d:%d",&n,&mm,&ss,&ff)==4&&n==1)trk[ntrk].lba=(mm*60+ss)*75+ff; }
    fclose(f); fseeko(bin,0,SEEK_END); leadout=(int)(ftello(bin)/2352); LOG("CD: %d tracks, leadout %d\n",ntrk,leadout);
}
static u16 request(u32 q){
    u32 x=((u32)r16(q+0x10)<<4)+r16(q+0xe); int cmd=r8(q+2);
    if(cmd==3){ int t; switch(r8(x)){
        case 0: w32(x+1,0); break;
        case 1: w32(x+2,r8(x+1)?msf(pos):(u32)pos); break;
        case 4: for(int i=0;i<4;i++){w8(x+1+i*2,i);w8(x+2+i*2,255);} break;
        case 6: w32(x+1,0x214); break;                   // door closed, audio capable
        case 7: w16(x+2,2048); break;
        case 8: w32(x+1,leadout); break;
        case 9: w8(x+1,1); break;                        // media not changed
        case 10: w8(x+1,1);w8(x+2,ntrk);w32(x+3,msf(leadout)); break;
        case 11: t=r8(x+1); if(t<1||t>ntrk)return 0x8108; w32(x+2,msf(trk[t].lba));w8(x+6,trk[t].audio?0x10:0x40); break;
        case 12: t=track_at(pos); { u32 r=(u32)(pos-trk[t].lba),a=msf(pos); w8(x+1,trk[t].audio?1:0x41);w8(x+2,(u8)(t/10<<4|t%10));w8(x+3,1);w8(x+4,r/4500);w8(x+5,r/75%60);w8(x+6,r%75);w8(x+7,0);w8(x+8,a>>16);w8(x+9,a>>8);w8(x+10,a); } break;
        case 15: w16(x+1,paused);w32(x+3,msf(startlba));w32(x+7,msf(end)); break;
        default: LOG("cd ioctl in %d\n",r8(x)); return 0x8103; } }
    else if(cmd==0x84){ u32 s=r32(q+0xe); int a=r8(q+0xd)?unmsf(s):(int)s; startlba=pos=a; end=a+(int)r32(q+0x12); if(end>leadout)end=leadout; playing=1;paused=0;secpos=588; LOG("CD play track %d lba %d..%d\n",track_at(a),a,end); }
    else if(cmd==0x85){ if(playing){playing=0;paused=1;} else paused=0; LOG("CD stop\n"); }
    else if(cmd==0x88){ if(paused){playing=1;paused=0;} }
    else if(cmd!=12&&cmd!=13&&cmd!=14&&cmd!=0x83&&cmd!=7) LOG("cd cmd %x\n",cmd);
    return 0x100|(playing?0x200:0);
}
void mscdex(u32*a,u32*b,u32*cx,u32*d,u32 es){
    (void)d; u32 q=es+(*b&0xffff);
    switch(*a&0xffff){
    case 0x1500: *b=bin?1:0; *cx=3; break;
    case 0x150b: *b=0xadad; *a=(*cx&0xffff)==3; break;
    case 0x150c: *b=0x20a; break; case 0x150d: w8(q,3); break;
    case 0x1510: w16(q+3,request(q)); break;
    default: LOG("mscdex %x\n",*a); }
}
int cd_render(s16*o,int n){
    if(!playing)return 0;
    for(int i=0;i<n;i++){
        if(secpos>=588){ if(pos>=end||!bin){playing=0;return i>0;} fseeko(bin,(off_t)pos*2352,SEEK_SET); if(fread(sec,1,2352,bin)!=2352){playing=0;return i>0;} if(!trk[track_at(pos)].audio)memset(sec,0,sizeof sec); pos++; secpos=0; }
        o[i*2]=sec[secpos*2];o[i*2+1]=sec[secpos*2+1];secpos++; }
    return 1;
}
void cd_stop(void){ playing=paused=0; secpos=588; }
