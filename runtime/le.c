// Loads a DOS/4GW program (LE format) from the player's own copy, relocated as tools/le.py does for the recompiler:
// BIAS keeps it clear of the low 1 MB (VGA, BIOS). mem must be zeroed. Returns 0 if the file is not one it can load.
#include "rt.h"
#include "le.h"
enum { BIAS=0x100000 };
static const u8*d; static size_t len; static int bad;
static u32 get(u64 o,int n){ if(o+(u64)n>len){bad=1;return 0;} u32 v=0; for(int i=0;i<n;i++)v|=(u32)d[o+(u64)i]<<(8*i); return v; }
int le_load(const char*path,u8*mem,u32 size,u32*entry,u32*esp){
    FILE*f=fopen(path,"rb"); if(!f)return 0; fseek(f,0,SEEK_END); long fl=ftell(f); rewind(f); u8*file=fl>0?malloc((size_t)fl):0;
    int ok=file&&fread(file,1,(size_t)fl,f)==(size_t)fl; fclose(f); if(!ok){free(file);return 0;} d=file; len=(size_t)fl; bad=0;
    struct { u32 base,room,page,pages; } ob[16]; u32 h=get(0x3c,4); if(get(h,2)!=0x454c)bad=1;
    u32 np=get(h+20,4),ps=get(h+40,4),last=get(h+44,4),objs=h+get(h+64,4),no=get(h+68,4),fpt=h+get(h+0x68,4),frt=h+get(h+0x6c,4),data=get(h+0x80,4);
    if(ps!=4096||!no||no>16||last>ps)bad=1;
    for(u32 i=0;!bad&&i<no;i++){ u32 o=objs+24*i,vs=get(o,4); ob[i].base=get(o+4,4)+BIAS; ob[i].page=get(o+12,4); ob[i].pages=get(o+16,4); ob[i].room=(u32)(((u64)vs+ps-1)/ps*ps);
        if((u64)ob[i].base+ob[i].room>size||(u64)ob[i].pages*ps>ob[i].room||!ob[i].page)bad=1; }
    for(u32 i=0;!bad&&i<no;i++) for(u32 k=0;!bad&&k<ob[i].pages;k++){ u32 pg=ob[i].page-1+k,n=pg==np-1?last:ps; u64 at=data+(u64)pg*ps; if(at+n>len)bad=1; else memcpy(mem+ob[i].base+k*ps,d+at,n); }
    for(u32 i=0;!bad&&i<no;i++) for(u32 k=0;!bad&&k<ob[i].pages;k++){ u32 pg=ob[i].page-1+k; u64 p=(u64)frt+get(fpt+4*(u64)pg,4),e=(u64)frt+get(fpt+4*(u64)pg+4,4);
        while(p<e&&!bad){ // one target, at one place or a list of places in this page
            u32 t=get(p,1),fl2=get(p+1,1),cnt=1; u64 src=p+2; p+=2; if(t&0x20)cnt=get(p++,1); else p+=2;
            u32 to=get(p++,1),off=0; if((t&15)!=2){ int n=fl2&0x10?4:2; off=get(p,n); p+=(u64)n; } if(t&0x20){src=p;p+=2*(u64)cnt;}
            if(!to||to>no){bad=1;break;} if((t&15)!=7)continue; u32 v=ob[to-1].base+off; // 32-bit offsets; selectors are the runtime's business
            for(u32 j=0;j<cnt;j++){ s64 q=(s64)k*ps+(s16)get(src+2*j,2); for(int b=0;b<4;b++)if(q+b>=0&&q+b<ob[i].room)mem[ob[i].base+(u64)(q+b)]=(u8)(v>>(8*b)); } } }
    u32 eo=get(h+24,4),so=get(h+32,4); if(!eo||eo>no||!so||so>no)bad=1; if(!bad){ *entry=ob[eo-1].base+get(h+28,4); *esp=ob[so-1].base+get(h+36,4); }
    free(file); d=0; return !bad;
}
