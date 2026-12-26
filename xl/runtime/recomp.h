/* Support code for statically recompiled x86. Generated C includes only this file. */
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

typedef struct CPU {
    u32 eax, ecx, edx, ebx, esp, ebp, esi, edi;
    u32 fs;                 /* linear address of the TEB */
    u32 df;                 /* direction flag */
    double st[8]; u32 top; u16 fcw, fsw;
    u32 trace[256]; u32 ti; /* recently entered functions, for crash reports */
} CPU;
typedef void (*rc_fn)(CPU *restrict c, u8 *restrict m);
typedef struct { u32 addr; rc_fn fn; } rc_entry;
extern const rc_entry rc_entries[]; extern const u32 rc_entry_count;

void rc_call(CPU *c, u8 *m, u32 addr);                       /* indirect call/jump */
_Noreturn void rc_trap(CPU *c, u32 addr, const char *why);

#define ENTER(a) (c->trace[c->ti++ & 255] = (a))
#define RC static inline __attribute__((always_inline, unused))

/* Unaligned guest memory */
#define ACC(n,T) RC T L##n(const u8 *m,u32 a){T v;memcpy(&v,m+a,sizeof v);return v;} \
                 RC void W##n(u8 *m,u32 a,T v){memcpy(m+a,&v,sizeof v);}
ACC(8,u8) ACC(16,u16) ACC(32,u32) ACC(64,u64) ACC(F32,float) ACC(F64,double)
#define PUSH(v) do{u32 _v=(v); c->esp-=4; W32(m,c->esp,_v);}while(0)
RC u32 rc_pop(CPU *c,u8 *m){u32 v=L32(m,c->esp);c->esp+=4;return v;}
#define POP() rc_pop(c,m)

/* Flags are locals (cf zf sf of) in each function, so unused ones are optimised out. */
#define FLAGS u32 cf=0,zf=0,sf=0,of=0,pf=0; (void)pf;(void)cf;(void)zf;(void)sf;(void)of;
#define BITS(T) (sizeof(T)*8)
#define MSB(T,v) ((u32)((T)(v)>>(BITS(T)-1))&1)
#define SZ(T,r) (zf=(T)(r)==0, sf=MSB(T,r))
#define ADD(T,r,x,y) T _a=(T)(x),_b=(T)(y),r=(T)(_a+_b); cf=r<_a; of=MSB(T,(_a^r)&(_b^r)); SZ(T,r)
#define ADC(T,r,x,y) T _a=(T)(x),_b=(T)(y),r=(T)(_a+_b+cf); cf=cf?r<=_a:r<_a; of=MSB(T,(_a^r)&(_b^r)); SZ(T,r)
#define SUB(T,r,x,y) T _a=(T)(x),_b=(T)(y),r=(T)(_a-_b); cf=_a<_b; of=MSB(T,(_a^_b)&(_a^r)); SZ(T,r)
#define SBB(T,r,x,y) T _a=(T)(x),_b=(T)(y),r=(T)(_a-_b-cf); cf=cf?_a<=_b:_a<_b; of=MSB(T,(_a^_b)&(_a^r)); SZ(T,r)
#define LOGIC(T,r,e) T r=(T)(e); cf=0; of=0; SZ(T,r)
#define INC(T,r,x) T _a=(T)(x),r=(T)(_a+1); of=MSB(T,r&(T)~_a); SZ(T,r)
#define DEC(T,r,x) T _a=(T)(x),r=(T)(_a-1); of=MSB(T,_a&(T)~r); SZ(T,r)
#define NEG(T,r,x) T _a=(T)(x),r=(T)(0-_a); cf=_a!=0; of=MSB(T,_a&r); SZ(T,r)
#define SHL(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(_n){u64 _w=(u64)r<<_n; cf=(u32)(_w>>BITS(T))&1; r=(T)_w; of=MSB(T,r)^cf; SZ(T,r);}
#define SHR(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(_n){of=MSB(T,r); cf=(u32)((u64)r>>(_n-1))&1; r=(T)((u64)r>>_n); SZ(T,r);}
#define SAR(T,ST,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(_n){s64 _w=(ST)r; of=0; cf=(u32)(_w>>(_n-1))&1; r=(T)(_w>>_n); SZ(T,r);}
#define ROL(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(_n){u32 _k=_n%BITS(T); if(_k) r=(T)(((u32)r<<_k)|((u32)r>>(BITS(T)-_k))); cf=r&1; of=MSB(T,r)^cf;}
#define ROR(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(_n){u32 _k=_n%BITS(T); if(_k) r=(T)(((u32)r>>_k)|((u32)r<<(BITS(T)-_k))); cf=MSB(T,r); of=MSB(T,r)^MSB(T,(T)(r<<1));}
#define RCR(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(sizeof(T)<4)_n%=BITS(T)+1; while(_n--){u32 _o=r&1; of=MSB(T,r)^cf; r=(T)((r>>1)|((T)cf<<(BITS(T)-1))); cf=_o;}
#define RCL(T,r,x,n) T r=(T)(x); u32 _n=(n)&31; if(sizeof(T)<4)_n%=BITS(T)+1; while(_n--){u32 _o=MSB(T,r); r=(T)((r<<1)|cf); cf=_o; of=MSB(T,r)^cf;}

#define CC_p  (pf)              /* only after sahf */
#define CC_o  (of)
#define CC_no (!of)
#define CC_b  (cf)
#define CC_ae (!cf)
#define CC_e  (zf)
#define CC_ne (!zf)
#define CC_be (cf|zf)
#define CC_a  (!(cf|zf))
#define CC_s  (sf)
#define CC_ns (!sf)
#define CC_l  (sf!=of)
#define CC_ge (sf==of)
#define CC_le (zf|(sf!=of))
#define CC_g  (!zf&(sf==of))

/* String instructions */
#define STRSTEP(T) (c->df ? -(u32)sizeof(T) : (u32)sizeof(T))
#define MOVS(N,T) (W##N(m,c->edi,L##N(m,c->esi)), c->esi+=STRSTEP(T), c->edi+=STRSTEP(T))
#define STOS(N,T) (W##N(m,c->edi,(T)c->eax), c->edi+=STRSTEP(T))
#define LODS(N,T) (c->eax=(u32)((c->eax&~(u32)(T)~0)|L##N(m,c->esi)), c->esi+=STRSTEP(T))
#define REP(x) while(c->ecx){x; c->ecx--;}
#define SCAS(N,T) {SUB(T,_r,c->eax,L##N(m,c->edi)); (void)_r; c->edi+=STRSTEP(T);}
#define CMPS(N,T) {SUB(T,_r,L##N(m,c->esi),L##N(m,c->edi)); (void)_r; c->esi+=STRSTEP(T); c->edi+=STRSTEP(T);}
#define REPNE(x) while(c->ecx){x c->ecx--; if(zf)break;}
#define REPE(x)  while(c->ecx){x c->ecx--; if(!zf)break;}

/* x87, evaluated as doubles (MSVC runs the FPU at 53-bit precision) */
#define ST(i) c->st[(c->top+(i))&7]
#define FPUSH(v) do{double _v=(v); c->top=(c->top-1)&7; c->st[c->top]=_v;}while(0)
#define FPOP() (c->top=(c->top+1)&7)
RC void rc_fcom(CPU *c,double a,double b){
    u16 f = isunordered(a,b)?0x4500 : a>b?0 : a<b?0x100 : 0x4000;
    c->fsw=(u16)((c->fsw&~0x4700)|f);
}
RC void rc_fxam(CPU *c){ double a=ST(0); u16 f=signbit(a)?0x200:0;
    f|= isnan(a)?0x100 : isinf(a)?0x500 : a==0?0x4000 : 0x400; c->fsw=(u16)((c->fsw&~0x4700)|f);}
#define FSW() ((u16)((c->fsw&~0x3800)|(c->top<<11)))
RC double rc_round(CPU *c,double v){ switch((c->fcw>>10)&3){case 0:return rint(v);case 1:return floor(v);case 2:return ceil(v);default:return trunc(v);} }
RC u16 rc_fist16(double v){return (v>=-32768.0&&v<=32767.0)?(u16)(s16)v:0x8000;}
RC u32 rc_fist32(double v){return (v>=-2147483648.0&&v<=2147483647.0)?(u32)(s32)v:0x80000000u;}
RC u64 rc_fist64(double v){return (v>=-9223372036854775808.0&&v<9223372036854775808.0)?(u64)(s64)v:0x8000000000000000ull;}
double rc_ld80(const u8 *m,u32 a); void rc_st80(u8 *m,u32 a,double v);
