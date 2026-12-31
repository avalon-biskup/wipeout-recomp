#include <sys/stat.h>
#include <unistd.h>
#include "rt.h"
#include "le.h"
#include "port.h"
#include <time.h>
#ifndef _WIN32
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <signal.h>
#include <sys/mman.h>
#include <execinfo.h>
#endif
u64 log_t0; cpu_t c; int budget, verbose; const char *root_dir = ".";
static void (**ftab)(void); static const struct module*mod; static jb_t exitjb;
#ifndef _WIN32
#ifdef __APPLE__
u64 now_ns(void){ return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
#else
u64 now_ns(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (u64)t.tv_sec*1000000000ull+(u64)t.tv_nsec; }
#endif
void nap_us(unsigned us){ usleep(us); }
#endif

static void dump(void){
    WARN("eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x\n",c.r[0],c.r[3],c.r[1],c.r[2],c.r[6],c.r[7],c.r[5],c.r[4]);
    WARN("recent functions (latest last):"); for(int i=40;i>0;i--) WARN(" %x",c.trace[(c.ti-i)&255]); WARN("\n");
}
static void die(void){ dump();
#ifndef _WIN32
    void*b[40]; int n=backtrace(b,40); backtrace_symbols_fd(b,n,2);
#endif
    fflush(0); _exit(3); }
void crash_at(u64 a){ WARN("host %llx guest %llx\n",(unsigned long long)a,(unsigned long long)(a-(u64)M)); die(); }
void trap(u32 a){ WARN("TRAP: untranslated instruction at %08x\n",a); die(); }
void div_error(u32 a){ static int n; if(n++<20) WARN("divide error at %08x (eax=%x edx=%x)\n",a,c.r[0],c.r[2]); c.r[0]=0; }
void hlt(void){ budget=0; nap_us(500); POLL(); }
#ifndef _WIN32
static void onsegv(int s, siginfo_t *si, void *u){ (void)u; WARN("signal %d\n",s); crash_at((u64)si->si_addr); }
#endif

// --- interrupts ---------------------------------------------------------
#define IRQ_MAGIC 0xffff0000u
static jb_t irqjb[32]; static int irqd; 
static void deliver(int vec);
static void bios_stub(int n){            // default handler for a hardware vector
    if(n==8){ w32(0x46c,r32(0x46c)+1); if(pmvec[0x1c].off!=BIOS_STUB+0x1c) deliver(0x1c); io_out(0x20,0x20,1); }
    else if(n==9){ kbd_bios_irq(); io_out(0x20,0x20,1); }
    else if(n>=0x70&&n<0x78){ io_out(0xa0,0x20,1); io_out(0x20,0x20,1); }
    else if(n==0x1c) ;
    else if(n>=0x0a&&n<0x10) io_out(0x20,0x20,1);
    else { c.eip=0; do_int(n); }
    IRET();
}
void dispatch(u32 a){
    if(a>=mod->base&&a<mod->end){
        if(ftab[a-mod->base]){ ftab[a-mod->base](); return; }
        u32 o=a-0x17a8da; if(mod==&mod_game&&o<0x300&&o%3==0){ do_int(o/3); RET(4); } // Watcom int386() "int N; ret" stubs
    }
    if(a>=BIOS_STUB&&a<BIOS_STUB+256){ bios_stub(a-BIOS_STUB); return; }
    WARN("DISPATCH: no function at %08x (add it to extra_entries.txt)\n",a); die();
}
// A callee came back to somewhere other than its call site: push/ret tricks, _chain_intr, stack switches.
void badret(u32 want){
    while(c.eip!=want){
        u32 d=c.eip-IRQ_MAGIC; if(d<32){ if((int)d<irqd) LONGJMP(irqjb[d]); }
        dispatch(c.eip);
    }
}
static void deliver(int vec){
    if(irqd>=30){ WARN("irq nesting too deep\n"); return; }
    u32 magic=IRQ_MAGIC+irqd; u32 fl=getfl();
    c.r[4]-=12; w32(c.r[4]+8,fl); w32(c.r[4]+4,c.seg[CS]); w32(c.r[4],magic); c.iff=0;
    int d=irqd++;
    if(!SETJMP(irqjb[d])){ dispatch(pmvec[vec].off); if(c.eip!=magic) badret(magic); }
    irqd=d;
}
// Not called poll(): on Linux that would stand in for the system one, which X11, Wayland and sound rely on.
void guest_poll(void){
    static u64 last; budget=400;
    u64 t=now_ns();
    if(t-last>20000){ last=t; hw_tick(t); }
    int n;
    for(int k=0;k<4&&c.iff&&!irq_hold&&(n=pic_next())>=0;k++) deliver(n<8?8+n:0x70+n-8);
}
void quit_game(int code){ fflush(0); _exit(code); }

// --- x87 slow paths -----------------------------------------------------
double rf80(u32 a){ u64 m=r64(a); u16 e=r16(a+8); if(!m&&!(e&0x7fff))return 0; double v=ldexp((double)m,(e&0x7fff)-16383-63); return e>>15?-v:v; }
void wf80(u32 a,double v){ if(v==0){w64(a,0);w16(a+8,signbit(v)?0x8000:0);return;} int e; double f=frexp(fabs(v),&e); w64(a,(u64)ldexp(f,64)); w16(a+8,(u16)((e+16382)|(signbit(v)?0x8000:0))); }
void fninit(void){ c.top=0;c.fcw=0x37f;c.fc=0; }
void fstenv(u32 a){ w32(a,c.fcw);w32(a+4,fsw());w32(a+8,0);for(int i=12;i<28;i+=4)w32(a+i,0); }
void fldenv(u32 a){ c.fcw=r16(a);u16 s=r16(a+4);c.top=s>>11&7;c.fc=s&0x4700; }
void fsave(u32 a){ fstenv(a);for(int i=0;i<8;i++)wf64(a+28+i*8,c.st[i]);fninit(); } // raw doubles, only ever read back by frstor
void frstor(u32 a){ fldenv(a);for(int i=0;i<8;i++)c.st[i]=rf64(a+28+i*8); }
void fprem(void){ ST(0)=fmod(ST(0),ST(1));c.fc=0; }
void fxam(void){ double v=ST(0); c.fc=(isnan(v)?0x100:isinf(v)?0x500:v==0?0x4000:0x400)|(signbit(v)?0x200:0); }

void guest_exit(int code){ (void)code; LONGJMP(exitjb); }
// Run one recompiled DOS program from a clean machine until it exits
static void run(const struct module*m){
    mod=m; free(ftab); ftab=calloc(m->end-m->base,sizeof*ftab); for(int i=0;i<m->n;i++)ftab[m->f[i].addr-m->base]=m->f[i].fn;
    memset(M,0,RAM_SIZE); memset(&c,0,sizeof c); irqd=0; budget=0;
    char at[64]; snprintf(at,sizeof at,"extracted/%s",m->program); u32 entry=0,esp=0; // the player's own copy
    if(!le_load(at,M,RAM_SIZE,&entry,&esp)||entry!=m->entry||esp!=m->esp){ WARN("%s is missing, or not the version this engine was made from\n",at); exit(1); }
    hw_init(); dos_init(); if(m==&mod_game)ws_init(); fninit();
    c.r[ESP]=m->esp; c.iff=1; c.zf=1; c.pr=0;
    setseg(CS,8);setseg(DS,0x10);setseg(SS,0x10);setseg(ES,0x24);
    if(!SETJMP(exitjb)) dispatch(m->entry);
    hw_stop();
}
extern const char *script_path;
// --drive SLOT[,PILOT[,TYPE]]: what the menus would have set (recomp.py skips them). The second time round, the race is over.
int drive_slot, drive_pilot, drive_type=2;
int drive_setup(void){
    if(!drive_slot)return 0; static int done; if(done++)quit_game(0);
    static const u8 circuit[16]={0,3,1,8,2,9,10,11,5,6,7,12,4,13,14,15}; u32 b=c.r[EBP]-0x12; int k=circuit[drive_slot];
    w8(b+0x21,1); w8(b+0x28,k); w8(b+0x29,drive_slot); w8(b+0x2a,drive_pilot); w8(b+0x2c,k>7); w8(b+0x2d,drive_pilot/2); w8(b+0x32,drive_type);
    w32(0x480b64,drive_pilot); w32(0x480b74,~0u); return 1;
}
// The launcher puts the game files beside the saves: on a Mac in ~/Library/Application Support/Wipeout, from the Linux AppImage in ~/.local/share/Wipeout. RECOMPLAUNCHER_DATA names another folder for all of it.
static void app_root(void){
#ifdef _WIN32
    win_setup();
#else
    char exe[2048]; const char*home=getenv("HOME"),*own=getenv("RECOMPLAUNCHER_DATA"); static char root[1100]; if(own&&!*own)own=0;
#ifdef __APPLE__
    u32 n=sizeof exe; if(_NSGetExecutablePath(exe,&n))return; char*x=strstr(exe,".app/Contents/MacOS/"); if(!x||(!home&&!own))return; strcpy(x,".app/Contents/Resources");
    if(own)snprintf(root,sizeof root,"%s",own); else snprintf(root,sizeof root,"%s/Library/Application Support/Wipeout",home); mkdir(root,0755);
#else
    ssize_t n=readlink("/proc/self/exe",exe,sizeof exe-32); if(n<=0)return; exe[n]=0; char*x=strstr(exe,"/usr/bin/wipeout"); if(!x)return; strcpy(x,"/usr/share/wipeout"); if(access(exe,R_OK))return;
    const char*data=getenv("XDG_DATA_HOME"); if(own)snprintf(root,sizeof root,"%s",own); else if(data&&*data=='/')snprintf(root,sizeof root,"%s/Wipeout",data); else if(home)snprintf(root,sizeof root,"%s/.local/share/Wipeout",home); else return;
    for(char*q=root+1;;q++) if(*q=='/'||!*q){ char k=*q; *q=0; mkdir(root,0755); *q=k; if(!k)break; }
#endif
    static const char*const d[]={"extracted","CD"}; for(int i=0;i<2;i++){ char from[2200],to[1200]; snprintf(from,sizeof from,"%s/%s",exe,d[i]); snprintf(to,sizeof to,"%s/%s",root,d[i]); if(access(from,R_OK))continue; unlink(to); if(symlink(from,to)){perror(to);return;} }
    char sv[1200]; snprintf(sv,sizeof sv,"%s/save",root); mkdir(sv,0755); snprintf(sv,sizeof sv,"%s/gen",root); char was[8]; if(readlink(sv,was,sizeof was)>0)unlink(sv); root_dir=root; // gen: a link that version 1.0.0 left
#endif
}
#ifdef _WIN32
#define realpath(a,b) _fullpath(b,a,sizeof b)
#endif
int main(int ac,char**av){ log_t0=now_ns(); app_root();
    const char *bin="CD/WipeO.bin"; int intro=-1;
    int ratio=-1,mfx=-1;
    for(int i=1;i<ac;i++){ if(!strcmp(av[i],"--ratio")&&i+1<ac){ const char*r=av[++i]; ratio=!strcmp(r,"4:3")?0:!strcmp(r,"16:9")?1:!strcmp(r,"16:10")?2:-1; if(ratio<0){WARN("--ratio 4:3 | 16:9 | 16:10\n");return 1;} } else if(!strcmp(av[i],"--metalfx")&&i+1<ac){ i++; if(strcmp(av[i],"on")&&strcmp(av[i],"off")){WARN("--metalfx on | off\n");return 1;} mfx=!strcmp(av[i],"on"); } else if(!strcmp(av[i],"--window")&&i+1<ac){ if(sscanf(av[++i],"%dx%d",&win_w,&win_h)!=2||win_w<320||win_h<200||win_w>16384||win_h>16384){WARN("--window WIDTHxHEIGHT\n");return 1;} } else if(!strcmp(av[i],"--fullscreen"))win_full=1; else if(!strcmp(av[i],"--intro"))intro=1; else if(!strcmp(av[i],"--no-intro"))intro=0; else if(!strcmp(av[i],"--controller")&&i+1<ac)pad_model=atoi(av[++i]); else if(!strcmp(av[i],"--buttons")&&i+1<ac)pad_buttons=av[++i]; else if(!strcmp(av[i],"-v"))verbose=1; else if(!strcmp(av[i],"--script")&&i+1<ac)script_path=av[++i]; else if(!strcmp(av[i],"--track")&&i+1<ac){ static char t[4096]; track_dir=realpath(av[++i],t); if(!track_dir){perror(av[i]);return 1;} } else if(!strcmp(av[i],"--drive")&&i+1<ac){ if(sscanf(av[++i],"%d,%d,%d",&drive_slot,&drive_pilot,&drive_type)<1||drive_slot<1||drive_slot>14||drive_pilot<0||drive_pilot>7||drive_type<1||drive_type>3){WARN("--drive TRACK(1-14)[,PILOT(0-7)[,TYPE(1 championship 2 single 3 time trial)]]\n");return 1;} } else if(!strcmp(av[i],"--root")&&i+1<ac)root_dir=av[++i]; else {WARN("usage: wipeout [--ratio 4:3|16:9|16:10] [--metalfx on|off] [--window WxH] [--fullscreen] [--no-intro] [--drive track[,pilot[,type]]] [--track dir] [--root dir] [-v] [--script file]\n");return 1;} }
    if(chdir(root_dir)){perror(root_dir);return 1;}
#ifdef _WIN32
    if(!win_reserve(M,1ull<<32,RAM_SIZE)){WARN("cannot reserve guest memory\n");return 1;}
#else
    void*p=mmap(M,1ull<<32,PROT_NONE,MAP_ANON|MAP_PRIVATE|MAP_NORESERVE,-1,0);
    if(p!=M){WARN("cannot reserve guest memory\n");return 1;}
    mprotect(M,RAM_SIZE,PROT_READ|PROT_WRITE);
    struct sigaction sa={.sa_sigaction=onsegv,.sa_flags=SA_SIGINFO|SA_ONSTACK}; static char ss[65536]; stack_t st={.ss_sp=ss,.ss_size=sizeof ss}; sigaltstack(&st,0);
    sigaction(SIGSEGV,&sa,0);sigaction(SIGBUS,&sa,0);sigaction(SIGILL,&sa,0);sigaction(SIGTRAP,&sa,0);
#endif
    gfx_classic=getenv("WIPEOUT_CLASSIC")!=0; gfx_60=!getenv("WIPEOUT_30");
    vid_init(); if(ratio<0&&script_path)ratio=0; if(intro<0)intro=!script_path&&!drive_slot; ratio=vid_pick_ratio(ratio,mfx); snd_init(); cd_init(bin);
    if(intro){ vid_43=1; run(&mod_movie); vid_43=0; }
    run(&mod_game); quit_game(0);
}
