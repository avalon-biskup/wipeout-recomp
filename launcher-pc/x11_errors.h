// On X11 a question about a window that has just gone (its frame, when a window is hidden) ends the program: that is libX11's default, and SDL leaves it so.
// The answer is only missing; nothing needs to end. Call it once SDL's video is up; on Wayland libX11 isn't loaded and nothing happens.
#pragma once
#include <dlfcn.h>
static int x11_ignore(void*display,void*event){ (void)display; (void)event; return 0; }
static inline void x11_errors(void){ void*d=dlopen("libX11.so.6",RTLD_LAZY|RTLD_NOLOAD); if(!d)return;
    typedef int(*handler)(void*,void*); typedef handler(*setter)(handler); setter s=(setter)dlsym(d,"XSetErrorHandler"); if(s)s(x11_ignore); }
