// Windows and Linux have no MetalFX: the 2x picture is scaled to the window by SDL instead.
#ifndef __APPLE__
#include "rt.h"
int mfx_supported(void){ return 1; }
int mfx_start(void*l){ (void)l; return 0; }
int mfx_present(const u32*px,int w,int h,float a){ (void)px;(void)w;(void)h;(void)a; return 0; }
void mfx_dump(const char*bmp){ (void)bmp; }
#endif
