// Which controller buttons do what in a race: --buttons thrust=a,fire=x+b,... (SDL's names; + for a choice of two). Used by both engines, this one and xl/.
#pragma once
#include <SDL3/SDL.h>
#include <string.h>
// A set of buttons: SDL's numbers as bits, and the triggers as two more.
#define PAD_BIT(b) (1u<<SDL_GAMEPAD_BUTTON_##b)
#define PAD_LT (1u<<30)
#define PAD_RT (1u<<31)
static inline Uint32 pad_bit(const char*n){ if(!strcmp(n,"lefttrigger"))return PAD_LT; if(!strcmp(n,"righttrigger"))return PAD_RT; int b=SDL_GetGamepadButtonFromString(n); return b>=0&&b<30?1u<<b:0; }
static inline const char*pad_name(int bit){ return bit==30?"lefttrigger":bit==31?"righttrigger":SDL_GetGamepadStringForButton((SDL_GamepadButton)bit); }
static inline Uint32 pad_held(SDL_Gamepad*g){ Uint32 h=0; for(int b=0;b<30&&b<SDL_GAMEPAD_BUTTON_COUNT;b++) if(SDL_GetGamepadButton(g,(SDL_GamepadButton)b))h|=1u<<b;
    if(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)>8000)h|=PAD_LT; if(SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8000)h|=PAD_RT; return h; }
// Fills SET for the actions that TEXT names; the others keep what they have. Unknown words are passed over.
static inline void pad_map(const char*text,const char*const*names,int n,Uint32*set){
    while(text&&*text){ char w[128]; size_t l=strcspn(text,","); SDL_snprintf(w,sizeof w,"%.*s",(int)l,text); text+=l+(text[l]==','); char*v=strchr(w,'='); if(!v)continue; *v++=0;
        for(int k=0;k<n;k++) if(!strcmp(w,names[k])){ set[k]=0; while(*v){ size_t e=strcspn(v,"+"); int more=v[e]=='+'; v[e]=0; set[k]|=pad_bit(v); v+=e+(size_t)more; } break; } }
}
