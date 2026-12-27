#pragma once
#include "cpu.h"
#include <stdio.h>
#include <stdlib.h>
#define RAM_SIZE 0x4000000u
#define PSP_LIN 0x1000u
#define ENV_LIN 0x2000u
#define BIOS_STUB 0xf8000u      // dispatch target range for default interrupt vectors
#define AX ((u16)c.r[EAX])
#define BX ((u16)c.r[EBX])
#define CX ((u16)c.r[ECX])
#define DX ((u16)c.r[EDX])
#define AL ((u8)c.r[EAX])
#define AH ((u8)(c.r[EAX]>>8))
#define BL ((u8)c.r[EBX])
extern int verbose; extern const char *root_dir; extern int drive_pilot, drive_type;
extern u64 log_t0;
#define LOG(...) do{if(verbose){fprintf(stderr,"[%6llu] ",(unsigned long long)((now_ns()-log_t0)/1000000));fprintf(stderr,__VA_ARGS__);}}while(0)
#define WARN(...) fprintf(stderr,__VA_ARGS__)
u64 now_ns(void);
// hw.c
void hw_init(void); void hw_tick(u64 now); void raise_irq(int n); int irq_busy(int n); int pic_next(void); void kbd_push(u8 code);
extern u8 vga_dac[768]; extern int vga_start; extern int vga_mode; extern u32 irq0_count, flips;
int kbd_bios_get(int remove); void kbd_bios_irq(void);
// dos.c
extern const char*track_dir; void dos_init(void); void int21(void); void int31(void); struct vec { u16 sel; u32 off; }; extern struct vec pmvec[256]; u32 selbase(u16 s);
// video.c
void vid_init(void); void vid_tick(u64 now); extern int mouse_dx, mouse_dy, mouse_btn, mouse_x, mouse_y;
// sound.c
void snd_init(void); void sb_wide(void); void snd_tick(u64 now); u32 sb_in(u32 port); void sb_out(u32 port, u8 v); void dma_out(u32 port, u8 v); u8 dma_in(u32 port);
// cd.c
void cd_init(const char *bin); void mscdex(u32 *eax, u32 *ebx, u32 *ecx, u32 *edx, u32 es_base); int cd_render(s16 *out, int frames);
void quit_game(int code);
void ws_init(void); void ws_opened(const char*name); int vid_pick_ratio(int preset,int mfx);
extern int vid_43, win_w, win_h, win_full, pad_model; extern const char*pad_buttons; u32 dos_heap_top(void);
// gfx.c / pacing
extern int gfx_scale, gfx_classic, gfx_front_ok, gfx_60, irq_hold; extern u8*gfx_front; extern u64 gfx_front_t;
void pace_ghost(void); void pace_real(void); void pace_single(void); void pace_present(void); int pace_racing(void); void vid_present(void);
// rumble.c
void rumble_wall(u32 ship); void rumble_sfx3(void); void rumble_sfx(void); void rumble_hit(u32 n); void rumble_tick(void); void rumble_mix(float*lo,float*hi);
// metal.m
int mfx_supported(void); int mfx_start(void*layer); int mfx_present(const u32*px,int w,int h,float aspect); void mfx_dump(const char*bmp);
void guest_exit(int code); void hw_stop(void); void snd_stop(void); void cd_stop(void);
