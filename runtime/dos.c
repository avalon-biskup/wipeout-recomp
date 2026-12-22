// DOS int 21h, DPMI int 31h, BIOS/mouse/MSCDEX software interrupts
#include "rt.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include "port.h"
struct vec pmvec[256]; static u32 selb[512]; static int nextsel=0x10; static u32 dta=PSP_LIN+0x80; static u32 rmvec[256];
static u32 xheap=0x500000, dosheap=0x10a0; // paragraph (not 64K-aligned: programs assume it never is)
static char cwd[4][128]; static int curdrv=3, fdm[64];
u32 dos_heap_top(void){ return xheap; }
u32 selbase(u16 s){ return selb[(s>>3)&511]; }
void setseg(int s,u16 v){ c.seg[s]=v; c.sb[s]=v?selbase(v):0; }
static u16 newsel(u32 base){ u16 s=(u16)(nextsel++<<3); selb[s>>3]=base; return s; }
static void str(u32 a,const char*s){ memcpy(M+a,s,strlen(s)+1); }
void dos_init(void){
    for(int h=5;h<64;h++) if(fdm[h]){ close(fdm[h]-1); fdm[h]=0; }
    xheap=0x500000; dosheap=0x10a0; nextsel=0x10; curdrv=3; dta=PSP_LIN+0x80; memset(cwd,0,sizeof cwd); memset(selb,0,sizeof selb); memset(rmvec,0,sizeof rmvec);
    for(int i=0;i<256;i++){ pmvec[i].sel=8; pmvec[i].off=BIOS_STUB+i; }
    selb[0x24>>3]=PSP_LIN; selb[0x2c>>3]=ENV_LIN;
    w16(PSP_LIN+0x2c,0x2c); w16(PSP_LIN+2,0xa000); w8(PSP_LIN+0x80,0); w8(PSP_LIN+0x81,13);
    u32 p=ENV_LIN; const char*env[]={"PATH=D:\\","BLASTER=A220 I5 D1 T4",0};
    for(int i=0;env[i];i++){ str(p,env[i]); p+=strlen(env[i])+1; } w8(p++,0); w16(p,1); str(p+2,"D:\\WIPEGAME.EXE");
    w16(0x410,0x21); w16(0x413,640); w8(0x449,3); w16(0x44a,80);
    mkdir("save",0755);
}
// Paths: every drive maps to save/ (writes) overlaid on extracted/ (the CD)
static void norm(u32 a,char*o){ // -> "/A/B"
    char in[260]; int n=0; while(n<258&&r8(a+n)){in[n]=r8(a+n);n++;} in[n]=0; char*p=in; int d=curdrv; if(in[0]&&in[1]==':'){d=(toupper(in[0])-'A')&3;p+=2;}
    char full[520]; if(*p=='\\'||*p=='/') snprintf(full,sizeof full,"%s",p); else snprintf(full,sizeof full,"%s/%s",cwd[d],p);
    char*parts[64];int np=0; for(char*t=strtok(full,"\\/");t;t=strtok(0,"\\/")){ if(!strcmp(t,"."))continue; if(!strcmp(t,"..")){if(np)np--;continue;} if(np<64)parts[np++]=t; }
    o[0]=0; for(int i=0;i<np;i++){strcat(o,"/");strcat(o,parts[i]);} for(char*q=o;*q;q++)*q=toupper(*q);
}
static void savep(const char*n,char*o){ sprintf(o,"save%s",n); } static void cdp(const char*n,char*o){ sprintf(o,"extracted%s",n); }
const char*track_dir; // --track: files here stand in for the ones of the slot given to --drive
static int trackp(const char*n,char*o,size_t z){ char d[32]; if(!track_dir)return 0; int l=snprintf(d,sizeof d,"/WIPEOUT/TRACK%02d/",drive_slot); if(strncmp(n,d,l))return 0; snprintf(o,z,"%s/%s",track_dir,n+l); return !access(o,R_OK); }
static void mkparents(char*p){ for(char*q=p+5;*q;q++) if(*q=='/'){*q=0;mkdir(p,0755);*q='/';} }
static void ok(void){ c.cf=0; } static void err(int e){ c.cf=1; W16(EAX,e); }
static int fdn(int h){ return h>=5&&h<64?fdm[h]-1:-1; }
static void opn(int mode,int create){
    char n[600],p[620]; norm(c.r[EDX],n); int fd=-1; savep(n,p);
    if(create){ mkparents(p); fd=open(p,O_RDWR|O_CREAT|O_TRUNC|O_BINARY,0644); }
    else { fd=open(p,(mode&3?O_RDWR:O_RDONLY)|O_BINARY); struct stat s; if(fd>=0&&!fstat(fd,&s)&&S_ISDIR(s.st_mode)){close(fd);fd=-1;} if(fd<0){ char t[1200]; if(!trackp(n,t,sizeof t)){cdp(n,p);snprintf(t,sizeof t,"%s",p);} fd=open(t,O_RDONLY|O_BINARY); if(fd>=0&&!fstat(fd,&s)&&S_ISDIR(s.st_mode)){close(fd);fd=-1;} } }
    LOG("open %s -> %d\n",n,fd); if(fd<0){err(2);return;} ws_opened(n);
    for(int h=5;h<64;h++) if(!fdm[h]){ fdm[h]=fd+1; c.r[EAX]=h; ok(); return; } close(fd); err(4);
}
static char fnames[256][16]; static char fpath[600]; static int fcnt,fidx;
static void findnext(void){
    if(fidx>=fcnt){err(18);return;} char p[900]; struct stat s; snprintf(p,sizeof p,"save%s/%s",fpath,fnames[fidx]); if(stat(p,&s)){snprintf(p,sizeof p,"extracted%s/%s",fpath,fnames[fidx]);stat(p,&s);}
    w8(dta+0x15,S_ISDIR(s.st_mode)?0x10:0x20); w16(dta+0x16,0);w16(dta+0x18,0x1f21); w32(dta+0x1a,(u32)s.st_size); memcpy(M+dta+0x1e,fnames[fidx],13); fidx++; ok();
}
static void findfirst(void){
    char n[600]; norm(c.r[EDX],n); char*sl=strrchr(n,'/'); if(!sl){err(18);return;} *sl=0; strcpy(fpath,n); const char*pat=sl+1; char pt[64]; snprintf(pt,sizeof pt,"%s",!strcmp(pat,"*.*")?"*":pat);
    fcnt=fidx=0; for(int k=0;k<2;k++){ char d[620]; if(k)cdp(n,d);else savep(n,d); DIR*D=opendir(d); if(!D)continue; struct dirent*e; while((e=readdir(D))&&fcnt<256){ if(e->d_name[0]=='.'||strlen(e->d_name)>12||!wildmatch(pt,e->d_name))continue; int dup=0; for(int i=0;i<fcnt;i++)if(!strcasecmp(fnames[i],e->d_name))dup=1; if(!dup)strcpy(fnames[fcnt++],e->d_name);} closedir(D);}
    LOG("findfirst %s/%s -> %d\n",n,pt,fcnt); findnext();
}
void int21(void){
    char n[600],p[620]; struct stat s; int fd;
    switch(AH){
    case 0x02: fputc(c.r[EDX]&255,stderr); break;
    case 0x06: if((c.r[EDX]&255)!=255)fputc(c.r[EDX]&255,stderr); else {c.zf=1;WL(EAX,0);} break;
    case 0x09: for(u32 a=c.r[EDX];r8(a)!='$';a++)fputc(r8(a),stderr); break;
    case 0x07: case 0x08: case 0x01: { int k=kbd_bios_get(1); WL(EAX,k<0?13:k); break; } case 0x0b: WL(EAX,kbd_bios_get(0)>=0?255:0); break;
    case 0x0e: curdrv=c.r[EDX]&3; WL(EAX,4); break; case 0x19: WL(EAX,curdrv); break;
    case 0x1a: dta=c.r[EDX]; break; case 0x2f: c.r[EBX]=dta; break;
    case 0x25: LOG("setvec %02x = %x:%x\n",AL,c.seg[DS],c.r[EDX]); pmvec[AL].sel=c.seg[CS]; pmvec[AL].off=c.r[EDX]; break;
    case 0x35: setseg(ES,8); c.r[EBX]=pmvec[AL].off; break;
    case 0x2a: { time_t t=time(0); struct tm*m=localtime(&t); WL(EAX,m->tm_wday); W16(ECX,m->tm_year+1900); W16(EDX,(m->tm_mon+1)<<8|m->tm_mday); break; }
    case 0x2c: { time_t t=time(0); struct tm*m=localtime(&t); W16(ECX,m->tm_hour<<8|m->tm_min); W16(EDX,m->tm_sec<<8|(now_ns()/10000000%100)); break; }
    case 0x30: c.r[EAX]=0x0007; W16(EBX,0xff00); W16(ECX,0); break;
    case 0x33: W16(EDX,0); break;
    case 0x36: W16(EAX,64); W16(EBX,0x8000); W16(ECX,512); W16(EDX,0xffff); break;
    case 0x39: norm(c.r[EDX],n); savep(n,p); mkparents(p); if(!mkdir(p,0755)||errno==EEXIST)ok();else err(3); break;
    case 0x3a: norm(c.r[EDX],n); savep(n,p); if(rmdir(p))err(3);else ok(); break;
    case 0x3b: norm(c.r[EDX],n); { int d=curdrv; if(r8(c.r[EDX]+1)==':')d=(toupper(r8(c.r[EDX]))-'A')&3; savep(n,p); int okk=!stat(p,&s); cdp(n,p); okk|=!stat(p,&s); LOG("chdir %s %d\n",n,okk); if(okk){snprintf(cwd[d],128,"%s",n);ok();}else err(3);} break;
    case 0x3c: case 0x5b: opn(2,1); break; case 0x3d: opn(AL,0); break;
    case 0x3e: fd=fdn(BX); if(fd<0){ if(BX<5)ok();else err(6); } else {close(fd);fdm[BX]=0;ok();} break;
    case 0x3f: fd=fdn(BX); if(fd<0){err(6);} else { ssize_t k=read(fd,M+c.r[EDX],c.r[ECX]); if(k<0)err(5); else {c.r[EAX]=(u32)k;ok();} } break;
    case 0x40: if(BX==1||BX==2){fwrite(M+c.r[EDX],1,c.r[ECX],stderr);c.r[EAX]=c.r[ECX];ok();break;} fd=fdn(BX); if(fd<0){err(6);break;}
        if(!c.r[ECX]){ ftruncate(fd,lseek(fd,0,SEEK_CUR)); c.r[EAX]=0; ok(); break; } { ssize_t k=write(fd,M+c.r[EDX],c.r[ECX]); if(k<0)err(5); else {c.r[EAX]=(u32)k;ok();} } break;
    case 0x41: norm(c.r[EDX],n); savep(n,p); if(unlink(p))err(2);else ok(); break;
    case 0x42: fd=fdn(BX); if(fd<0){err(6);} else { off_t o=lseek(fd,(s32)(CX<<16|DX),AL); if(o<0)err(25); else {W16(EDX,o>>16);W16(EAX,o);ok();} } break;
    case 0x43: norm(c.r[EDX],n); savep(n,p); if(stat(p,&s)){cdp(n,p); if(stat(p,&s)){err(2);break;}} if(!AL)W16(ECX,S_ISDIR(s.st_mode)?0x10:0x20); ok(); break;
    case 0x44: if(AL==0){ if(BX<5)W16(EDX,0x80d3); else if(fdn(BX)<0){err(6);break;} else W16(EDX,0x03); ok(); } else if(AL==8){W16(EAX,1);ok();} else err(1); break;
    case 0x47: { int d=c.r[EDX]&255; d=d?(d-1)&3:curdrv; str(c.r[ESI],cwd[d][0]?cwd[d]+1:""); for(u32 a=c.r[ESI];r8(a);a++)if(r8(a)=='/')w8(a,'\\'); ok(); break; }
    case 0x48: { u32 para=BX; if(dosheap+para>0xa000){W16(EBX,0xa000-dosheap);err(8);break;} W16(EAX,dosheap); dosheap+=para; ok(); break; }
    case 0x49: case 0x4a: ok(); break;
    case 0x4c: LOG("program exit code %d\n",AL); guest_exit(AL); break;
    case 0x4e: findfirst(); break; case 0x4f: findnext(); break;
    case 0x56: { char q[620]; norm(c.r[EDX],n); savep(n,p); norm(c.r[EDI],n); savep(n,q); if(rename(p,q))err(2);else ok(); break; }
    case 0x57: W16(ECX,0);W16(EDX,0x1f21);ok(); break; case 0x58: W16(EAX,0);ok(); break; case 0x62: W16(EBX,0x24); break; case 0x63: WL(EAX,255); break;
    case 0xff: if(AL==0&&DX==0x78){ c.r[EAX]=0x47530004; } break; // DOS/4G presence check
    default: WARN("int21 AH=%02x unhandled\n",AH); c.cf=1;
    }
}
static void mouse(void){
    switch(AX){ case 0: case 0x21: W16(EAX,0xffff);W16(EBX,2);break; case 3: W16(EBX,mouse_btn);W16(ECX,mouse_x);W16(EDX,mouse_y);break;
    case 4: mouse_x=CX;mouse_y=DX;break; case 0xb: W16(ECX,mouse_dx);W16(EDX,mouse_dy);mouse_dx=mouse_dy=0;break; case 5: case 6: W16(EAX,mouse_btn);W16(EBX,0);break; default: break; }
}
static void video(void){
    switch(AH){ case 0: vga_mode=AL&0x7f; LOG("video mode %x\n",AL); memset(M+0xa0000,0,0x20000); vga_start=0; w8(0x449,vga_mode); break;
    case 0xf: WL(EAX,vga_mode); WH(EAX,vga_mode==0x13?40:80); break; case 0x1a: W16(EAX,0x1a);W16(EBX,8);break;
    case 0x4f: WARN("VESA call %04x\n",AX); W16(EAX,0x014f); break; 
    case 0x10: if(AL==0x12) for(int i=0;i<CX;i++)for(int k=0;k<3;k++)vga_dac[((BX+i)&255)*3+k]=r8(c.sb[ES]+c.r[EDX]+i*3+k)&63; break;
    default: LOG("int10 %04x\n",AX); }
}
static u32 seg2lin(u32 s){ return (s&0xffff)<<4; }
void int31(void){
    c.cf=0; u32 a; LOG("dpmi %04x bx=%x cx=%x dx=%x\n",AX,BX,CX,DX);
    switch(AX){
    case 0x0000: { u16 s=newsel(0); for(int i=1;i<CX;i++)newsel(0); W16(EAX,s); break; }
    case 0x0001: break; case 0x0002: W16(EAX,newsel(seg2lin(BX))); break; case 0x0003: W16(EAX,8); break;
    case 0x0006: a=selbase(BX); W16(ECX,a>>16); W16(EDX,a); break;
    case 0x0007: selb[(BX>>3)&511]=CX<<16|DX; break; case 0x0008: case 0x0009: break; case 0x000a: W16(EAX,newsel(selbase(BX))); break;
    case 0x0100: if(dosheap+BX>0xa000){c.cf=1;W16(EAX,8);W16(EBX,0xa000-dosheap);break;} a=dosheap; dosheap+=BX; W16(EAX,a); W16(EDX,newsel(a<<4)); break;
    case 0x0101: break;
    case 0x0200: W16(ECX,rmvec[BL]>>16);W16(EDX,rmvec[BL]); break; case 0x0201: rmvec[BL]=CX<<16|DX; break;
    case 0x0202: case 0x0203: case 0x0210: case 0x0212: W16(ECX,8); c.r[EDX]=BIOS_STUB; break;
    case 0x0204: W16(ECX,pmvec[BL].sel); c.r[EDX]=pmvec[BL].off; break;
    case 0x0205: LOG("pm setvec %02x = %x\n",BL,c.r[EDX]); pmvec[BL].sel=CX; pmvec[BL].off=c.r[EDX]; break;
    case 0x0300: { u32 q=c.sb[ES]+c.r[EDI]; int n=BL; LOG(" rm int %02x ax=%x bx=%x cx=%x dx=%x es=%x\n",n,r16(q+0x1c),r16(q+0x10),r16(q+0x18),r16(q+0x14),r16(q+0x22));
        u32 rg[4]={r32(q+0x1c),r32(q+0x10),r32(q+0x18),r32(q+0x14)}; 
        if(n==0x2f&&(rg[0]>>8&255)==0x15) mscdex(&rg[0],&rg[1],&rg[2],&rg[3],seg2lin(r16(q+0x22)));
        else { cpu_t sv=c; c.r[EAX]=rg[0];c.r[EBX]=rg[1];c.r[ECX]=rg[2];c.r[EDX]=rg[3]; c.sb[ES]=seg2lin(r16(q+0x22)); do_int(n); rg[0]=c.r[EAX];rg[1]=c.r[EBX];rg[2]=c.r[ECX];rg[3]=c.r[EDX]; w16(q+0x20,(u16)getfl()); memcpy(&c,&sv,sizeof c); c.cf=0; }
        w32(q+0x1c,rg[0]);w32(q+0x10,rg[1]);w32(q+0x18,rg[2]);w32(q+0x14,rg[3]); break; }
    case 0x0301: case 0x0302: WARN("dpmi rm call\n"); break; case 0x0303: W16(ECX,0xf000);W16(EDX,0); break;
    case 0x0305: W16(EAX,0); break;
    case 0x0400: W16(EAX,0x5a);W16(EBX,5);WL(ECX,4);W16(EDX,0x870); break;
    case 0x0500: a=c.sb[ES]+c.r[EDI]; for(int i=0;i<12;i++)w32(a+i*4,~0u); { u32 f=0x3e00000-xheap-0x10000; if(f>0x1000000)f=0x1000000; w32(a,f); w32(a+4,f>>12);w32(a+8,f>>12);w32(a+0xc,f>>12);w32(a+0x10,f>>12);w32(a+0x14,f>>12);w32(a+0x18,f>>12);w32(a+0x1c,f>>12); } break;
    case 0x0501: { u32 sz=((u32)BX<<16|CX); sz=(sz+0xfff)&~0xfffu; if(xheap+sz>0x3e00000||!sz){c.cf=1;W16(EAX,0x8013);break;} a=xheap; xheap+=sz; LOG(" alloc %x at %x\n",sz,a); W16(EBX,a>>16);W16(ECX,a);W16(ESI,a>>16);W16(EDI,a); break; }
    case 0x0502: break; case 0x0503: c.cf=1; break;
    case 0x0600: case 0x0601: case 0x0702: case 0x0703: break;
    case 0x0604: W16(EBX,0);W16(ECX,0x1000); break;
    case 0x0800: break;
    case 0x0900: a=c.iff;c.iff=0;WL(EAX,a);break; case 0x0901: a=c.iff;c.iff=1;WL(EAX,a);break; case 0x0902: WL(EAX,c.iff);break;
    default: WARN("dpmi %04x unhandled\n",AX); c.cf=1;
    }
}
void do_int(int n){
    switch(n){
    case 0x10: video(); break; case 0x21: int21(); break; case 0x31: int31(); break; case 0x33: mouse(); break;
    case 0x16: { int k; switch(AH){case 0: case 0x10: k=kbd_bios_get(1); W16(EAX,k<0?0:k); break; case 1: case 0x11: k=kbd_bios_get(0); c.zf=k<0; if(k>=0)W16(EAX,k); break; case 2: WL(EAX,0); break;} break; }
    case 0x1a: if(AH==0){ W16(ECX,r16(0x46e));W16(EDX,r16(0x46c));WL(EAX,0);} break;
    case 0x11: W16(EAX,0x21); break; case 0x12: W16(EAX,640); break; case 0x15: c.cf=1; WH(EAX,0x86); break;
    case 0x2f: if(AH==0x15){ mscdex(&c.r[0],&c.r[3],&c.r[1],&c.r[2],c.sb[ES]); } break;
    case 3: break;
    default: WARN("int %02x ax=%x unhandled\n",n,AX);
    }
}

// DOS wildcards: * and ?, letters in any case
int wildmatch(const char*p,const char*n){
    if(!*p) return !*n;
    if(*p=='*') { for(;;){ if(wildmatch(p+1,n)) return 1; if(!*n) return 0; n++; } }
    return *n&&(*p=='?'||toupper((u8)*p)==toupper((u8)*n))&&wildmatch(p+1,n+1);
}
