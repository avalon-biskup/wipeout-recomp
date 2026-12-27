// SDL3 window, input, and scripted input for automated tests
#include "rt.h"
#ifndef __APPLE__
#define SDL_MAIN_HANDLED
#define FXNAME "2X RESOLUTION"
#define FXKEY "2X RES"
#else
#define FXNAME "METALFX 2X UPSCALING"
#define FXKEY "METALFX"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "padmap.h"
static SDL_Window*win; static SDL_Renderer*ren; static SDL_Texture*tex; int mouse_dx,mouse_dy,mouse_btn,mouse_x=160,mouse_y=100; const char*script_path; static u32 fb[852*400]; static u64 t0; int vid_43; // vid_43: show a plain 320x200 picture whatever the ratio
int win_w,win_h,win_full; // --window, --fullscreen
static void fullscreen(int on){ SDL_SetWindowFullscreen(win,on); if(on)SDL_HideCursor(); else SDL_ShowCursor(); }
struct ev { u32 ms; char cmd[8], arg[200]; }; static struct ev*evs; static int nev,iev;
static const struct { SDL_Scancode s; u16 x; } km[]={
 {SDL_SCANCODE_ESCAPE,1},{SDL_SCANCODE_1,2},{SDL_SCANCODE_2,3},{SDL_SCANCODE_3,4},{SDL_SCANCODE_4,5},{SDL_SCANCODE_5,6},{SDL_SCANCODE_6,7},{SDL_SCANCODE_7,8},{SDL_SCANCODE_8,9},{SDL_SCANCODE_9,10},{SDL_SCANCODE_0,11},{SDL_SCANCODE_MINUS,12},{SDL_SCANCODE_EQUALS,13},{SDL_SCANCODE_BACKSPACE,14},{SDL_SCANCODE_TAB,15},
 {SDL_SCANCODE_Q,16},{SDL_SCANCODE_W,17},{SDL_SCANCODE_E,18},{SDL_SCANCODE_R,19},{SDL_SCANCODE_T,20},{SDL_SCANCODE_Y,21},{SDL_SCANCODE_U,22},{SDL_SCANCODE_I,23},{SDL_SCANCODE_O,24},{SDL_SCANCODE_P,25},{SDL_SCANCODE_LEFTBRACKET,26},{SDL_SCANCODE_RIGHTBRACKET,27},{SDL_SCANCODE_RETURN,28},{SDL_SCANCODE_LCTRL,29},
 {SDL_SCANCODE_A,30},{SDL_SCANCODE_S,31},{SDL_SCANCODE_D,32},{SDL_SCANCODE_F,33},{SDL_SCANCODE_G,34},{SDL_SCANCODE_H,35},{SDL_SCANCODE_J,36},{SDL_SCANCODE_K,37},{SDL_SCANCODE_L,38},{SDL_SCANCODE_SEMICOLON,39},{SDL_SCANCODE_APOSTROPHE,40},{SDL_SCANCODE_GRAVE,41},{SDL_SCANCODE_LSHIFT,29},{SDL_SCANCODE_BACKSLASH,43},
 {SDL_SCANCODE_Z,44},{SDL_SCANCODE_X,45},{SDL_SCANCODE_C,46},{SDL_SCANCODE_V,47},{SDL_SCANCODE_B,48},{SDL_SCANCODE_N,49},{SDL_SCANCODE_M,50},{SDL_SCANCODE_COMMA,51},{SDL_SCANCODE_PERIOD,52},{SDL_SCANCODE_SLASH,53},{SDL_SCANCODE_RSHIFT,29},{SDL_SCANCODE_KP_MULTIPLY,55},{SDL_SCANCODE_LALT,56},{SDL_SCANCODE_SPACE,57},{SDL_SCANCODE_CAPSLOCK,58},
 {SDL_SCANCODE_F1,59},{SDL_SCANCODE_F2,60},{SDL_SCANCODE_F3,61},{SDL_SCANCODE_F4,62},{SDL_SCANCODE_F5,63},{SDL_SCANCODE_F6,64},{SDL_SCANCODE_F7,65},{SDL_SCANCODE_F8,66},{SDL_SCANCODE_F9,67},{SDL_SCANCODE_F10,68},{SDL_SCANCODE_F11,87},{SDL_SCANCODE_F12,88},
 {SDL_SCANCODE_KP_7,71},{SDL_SCANCODE_KP_8,72},{SDL_SCANCODE_KP_9,73},{SDL_SCANCODE_KP_MINUS,74},{SDL_SCANCODE_KP_4,75},{SDL_SCANCODE_KP_5,76},{SDL_SCANCODE_KP_6,77},{SDL_SCANCODE_KP_PLUS,78},{SDL_SCANCODE_KP_1,79},{SDL_SCANCODE_KP_2,80},{SDL_SCANCODE_KP_3,81},{SDL_SCANCODE_KP_0,82},{SDL_SCANCODE_KP_PERIOD,83},
 {SDL_SCANCODE_UP,0x148},{SDL_SCANCODE_DOWN,0x150},{SDL_SCANCODE_LEFT,0x14b},{SDL_SCANCODE_RIGHT,0x14d},{SDL_SCANCODE_HOME,0x147},{SDL_SCANCODE_END,0x14f},{SDL_SCANCODE_PAGEUP,0x149},{SDL_SCANCODE_PAGEDOWN,0x151},{SDL_SCANCODE_INSERT,0x152},{SDL_SCANCODE_DELETE,0x153},{SDL_SCANCODE_RCTRL,0x11d},{SDL_SCANCODE_RALT,0x138},{SDL_SCANCODE_KP_ENTER,0x11c},{SDL_SCANCODE_KP_DIVIDE,0x135}};
static void key(SDL_Scancode s,int down){ if(drive_slot&&down&&s==SDL_SCANCODE_ESCAPE)quit_game(0); if(vid_43&&(s==SDL_SCANCODE_RETURN||s==SDL_SCANCODE_KP_ENTER||s==SDL_SCANCODE_SPACE))s=SDL_SCANCODE_ESCAPE; /* skip the intro */ for(unsigned i=0;i<sizeof km/sizeof*km;i++) if(km[i].s==s){ if(km[i].x&0x100)kbd_push(0xe0); kbd_push((km[i].x&0x7f)|(down?0:0x80)); } }
// gamepad -> the game's default keys
static void sc(int x,int down){ if(x&0x100)kbd_push(0xe0); kbd_push((u8)((x&0x7f)|(down?0:0x80))); }
static bool SDLCALL vpad_rumble(void*u,Uint16 l,Uint16 h){ (void)u; static int n; if(n++<400)WARN("vpad rumble %d%% %d%%\n",l*100/65535,h*100/65535); return true; }
static SDL_JoystickID vpads[4];
static void vpad(int k){ SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type=SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes=6; d.nbuttons=15; d.name="test pad"; d.Rumble=vpad_rumble; vpads[k]=SDL_AttachVirtualJoystick(&d); WARN("vpad %u\n",vpads[k]); }
// motors: only while the pad is the thing being played with
static SDL_Gamepad*shaking;
static void pad_rumble(SDL_Gamepad*g,u64 used){
    static u64 next; static Uint16 ol,oh; u64 t=now_ns(); if(t<next)return; next=t+16000000ull; float l=0,h=0; if(t-used<20000000000ull)rumble_mix(&l,&h);
    static u64 sent; if(g!=shaking){ if(shaking)SDL_RumbleGamepad(shaking,0,0,0); shaking=g; ol=oh=0; } Uint16 L=(Uint16)(l*65535),H=(Uint16)(h*65535); if(L==ol&&H==oh&&(!(L|H)||t-sent<100000000ull))return; sent=t; ol=L;oh=H; SDL_RumbleGamepad(g,L,H,L|H?250:0); }
const char*pad_buttons; // --buttons, see padmap.h
int pad_model;      // --controller: 0 any, -1 none, or one model (its maker's number << 16 | its own)
// Every controller plays: the first in the list may be one that nobody holds. The motors are those of the last one used.
static void pad_tick(void){
    static u64 used,scan; static SDL_Gamepad*pads[8],*last; static u8 was[16]; u64 t=now_ns(); if(pad_model==-1)return;
    for(int i=0;i<8;i++) if(pads[i]&&!SDL_GamepadConnected(pads[i])){ if(last==pads[i])last=0; if(shaking==pads[i])shaking=0; SDL_CloseGamepad(pads[i]); pads[i]=0; }
    if(t>=scan){ scan=t+1000000000ull; int n=0; SDL_JoystickID*id=SDL_GetGamepads(&n); for(int k=0;id&&k<n;k++) if(!SDL_GetGamepadFromID(id[k])&&(!pad_model||pad_model==(int)((u32)SDL_GetGamepadVendorForID(id[k])<<16|SDL_GetGamepadProductForID(id[k])))) for(int i=0;i<8;i++) if(!pads[i]){ pads[i]=SDL_OpenGamepad(id[k]); if(pads[i])WARN("gamepad: %s\n",SDL_GetGamepadName(pads[i])); break; } SDL_free(id); }
    // In the menus every button has its fixed key; in a race the buttons do what --buttons says.
    enum{THRUST,FIRE,VIEW,LEFT,RIGHT,PAUSE,ACTS, ENTER=9,ESC,P,N}; static const char*const names[ACTS]={"thrust","fire","view","left","right","pause"}; static const u16 keys[N]={0x14b,0x14d,0x148,0x150,29,56,15,44,45,28,1,25};
    static Uint32 menu[N]={PAD_BIT(DPAD_LEFT),PAD_BIT(DPAD_RIGHT),PAD_BIT(DPAD_UP),PAD_BIT(DPAD_DOWN),PAD_BIT(SOUTH),PAD_BIT(WEST)|PAD_BIT(EAST),PAD_BIT(NORTH),PAD_BIT(LEFT_SHOULDER)|PAD_LT,PAD_BIT(RIGHT_SHOULDER)|PAD_RT,PAD_BIT(START)|PAD_BIT(SOUTH),PAD_BIT(BACK)},race[N],pause;
    if(!pause){ Uint32 act[ACTS]; memcpy(act,menu+4,5*sizeof*act); act[PAUSE]=PAD_BIT(START); pad_map(pad_buttons,names,ACTS,act); memcpy(race,menu,sizeof race); memcpy(race+4,act,5*sizeof*act); race[ENTER]=0; for(int k=0;k<ACTS;k++)race[ESC]&=~act[k]; pause=act[PAUSE]|1u<<29; }
    Uint32 held=0; u8 on[N]={0};
    for(int i=0;i<8;i++){ SDL_Gamepad*g=pads[i]; if(!g)continue; if(!last)last=g; Uint32 h=pad_held(g); int x=SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTX),y=SDL_GetGamepadAxis(g,SDL_GAMEPAD_AXIS_LEFTY),d[4]={x<-12000,x>12000,y<-16000,y>16000};
        for(int k=0;k<4;k++) if(d[k]){ on[k]=1; h|=1u<<29; } if(h){ used=t; last=g; } held|=h&~(1u<<29); }
    // A button held while a race begins or stops must not do its other job at once: Start would pause and continue. Pictures may stall in a race, so it ends a little late.
    // The two words are the game's own: its pause menu is open, and its question whether to quit.
    static u64 raced,paused; static int racing; static Uint32 block; if(pace_racing())raced=t; int now=raced&&t-raced<600000000ull&&!vid_43&&!r32(0x481e7c)&&!r32(0x481e50); if(now!=racing){ racing=now; block=now?held&(PAD_BIT(SOUTH)|PAD_BIT(EAST)|PAD_BIT(WEST)|PAD_BIT(START)|PAD_BIT(BACK)):held; } block&=held;
    for(int k=0;k<N;k++){ Uint32 h=held&(racing?race:menu)[k]; if(h&~block||(h&&was[k]))on[k]=1; }
    // Pause is Enter, which leaves the demo and the results and does nothing in a race, and then P.
    static int wasp; int p=racing&&(held&~block&pause); if(p&&!wasp&&!paused)paused=t; wasp=p; if(paused){ u64 ms=(t-paused)/1000000; if(ms<60)on[ENTER]=1; if(ms>=90)on[P]=1; if(ms>=190)on[P]=0,paused=0; }
    for(int k=0;k<N;k++) if(on[k]!=was[k]){ was[k]=on[k]; sc(vid_43&&(keys[k]==28||keys[k]==29)?1:keys[k],on[k]); }
    if(getenv("WIPEOUT_VPAD"))used=t; if(last)pad_rumble(last,used);
}
static int fbw,fbh;
static void render_fb(void){ // current picture -> fb (fbw x fbh)
    u32 pal[256]; for(int i=0;i<256;i++){ u8*p=vga_dac+i*3; pal[i]=0xff000000|(u32)(p[0]<<2|p[0]>>4)<<16|(u32)(p[1]<<2|p[1]>>4)<<8|(u32)(p[2]<<2|p[2]>>4); }
    if(gfx_front_ok&&!vid_43){ // a finished 3D frame; give it up once the game draws something straight to the screen
        static u64 of; static u32 base; static int have; if(of!=gfx_front_t){of=gfx_front_t;have=0;}
        if(now_ns()-gfx_front_t>80000000ull){ u32 h=0; for(u32 i=0;i<(u32)ws_w*200;i+=4)h=h*31+r32(0xa0000+i); if(!have){have=1;base=h;} else if(h!=base)gfx_front_ok=0; } }
    if(gfx_front_ok&&!vid_43){ fbw=ws_w*gfx_scale; fbh=200*gfx_scale; for(int i=0;i<fbw*fbh;i++)fb[i]=pal[gfx_front[i]]; return; }
    int w=vid_43?320:ws_w,k=gfx_scale; const u8*s=M+0xa0000; u32 st=w==320?(u32)vga_start*4:0, m=w==320?0xffff:0x1ffff; fbw=w*k; fbh=200*k;
    for(int y=0;y<fbh;y++) for(int x=0;x<fbw;x++) fb[y*fbw+x]=pal[s[(st+(u32)(y/k*w+x/k))&m]];
}
static void shot(const char*f){ render_fb(); SDL_Surface*s=SDL_CreateSurfaceFrom(fbw,fbh,SDL_PIXELFORMAT_XRGB8888,fb,fbw*4); SDL_SaveBMP(s,f); SDL_DestroySurface(s); WARN("shot %s\n",f); }
static u64 presented; static int metal; u32 vid_frames; u64 vid_times[4096];
void vid_present(void){
    presented=now_ns(); vid_times[vid_frames++&4095]=presented; render_fb();
    static const float asp[3]={4/3.f,16/9.f,1.6f}; float a=vid_43?4/3.f:asp[ws_w==320?0:ws_w==426?1:2];
    if(metal&&mfx_present(fb,fbw,fbh,a))return;
    SDL_Rect up={0,0,fbw,fbh}; SDL_UpdateTexture(tex,&up,fb,fbw*4); SDL_RenderClear(ren); SDL_FRect from={0,0,(float)fbw,(float)fbh};
    if(vid_43){ int W,H; SDL_RendererLogicalPresentation lp; SDL_GetRenderLogicalPresentation(ren,&W,&H,&lp); SDL_FRect to={(float)(W-960)/2,0,960,720}; SDL_RenderTexture(ren,tex,&from,&to); }
    else SDL_RenderTexture(ren,tex,&from,0);
    SDL_RenderPresent(ren);
}
void vid_init(void){
    SDL_SetMainReady(); SDL_SetAppMetadata("Wipeout","1.0","wipeout"); if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMEPAD)){WARN("SDL: %s\n",SDL_GetError());exit(1);}
    win=SDL_CreateWindow("Wipeout",win_w?win_w:960,win_h?win_h:720,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY|(win_full?SDL_WINDOW_FULLSCREEN:0)); if(win_full)SDL_HideCursor(); ren=SDL_CreateRenderer(win,0); if(getenv("WIPEOUT_VPAD"))for(int i=0;i<atoi(getenv("WIPEOUT_VPAD"))&&i<4;i++)vpad(i); if(!ren){WARN("SDL: %s\n",SDL_GetError());exit(1);}
    t0=now_ns();
    if(script_path){ FILE*f=fopen(script_path,"r"); if(!f){perror(script_path);exit(1);} evs=calloc(4096,sizeof*evs); char l[300]; while(nev<4096&&fgets(l,sizeof l,f)) if(sscanf(l,"%u %7s %199[^\n]",&evs[nev].ms,evs[nev].cmd,evs[nev].arg)>=2)nev++; fclose(f); }
}
// Launch screen: choose the aspect ratio. Returns the choice; the last one is remembered in save/ratio.
static const struct{const char*name,*sub;int w,win;}rt[3]={{"4:3","ORIGINAL",320,960},{"16:9","WIDESCREEN",426,1280},{"16:10","WIDESCREEN",384,1152}};
static void text(float x,float y,float k,const char*s){ SDL_SetRenderScale(ren,k,k); SDL_RenderDebugText(ren,x/k-(float)strlen(s)*4,y/k,s); SDL_SetRenderScale(ren,1,1); }
int vid_pick_ratio(int preset,int mfx){ // mfx: 1 on, 0 off, -1 as last time
    int sel=preset,can=mfx_supported(),fx=mfx; FILE*mf; if(fx<0&&preset<0){ fx=can; mf=fopen("save/metalfx","r"); if(mf){ if(fscanf(mf,"%d",&fx)!=1)fx=can; fclose(mf); } } if(fx<0||!can)fx=0;
    if(preset<0){
        sel=0; FILE*f=fopen("save/ratio","r"); if(f){ if(fscanf(f,"%d",&sel)!=1||sel<0||sel>2)sel=0; fclose(f); }
        SDL_SetRenderLogicalPresentation(ren,960,720,SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_FRect box[3]; for(int i=0;i<3;i++){ float h=132,w=h*(float)(i==0?4/3.:i==1?16/9.:1.6); box[i]=(SDL_FRect){200+280*(float)i-w/2,290,w,h}; }
        SDL_Gamepad*g=0; int n; SDL_JoystickID*id=SDL_GetGamepads(&n); if(id&&n)g=SDL_OpenGamepad(id[0]); SDL_free(id);
        for(int done=0;!done;){
            SDL_Event e; while(SDL_PollEvent(&e)){ SDL_ConvertEventToRenderCoordinates(ren,&e);
                if(e.type==SDL_EVENT_QUIT) quit_game(0);
                else if(e.type==SDL_EVENT_GAMEPAD_ADDED&&!g) g=SDL_OpenGamepad(e.gdevice.which);
                else if(e.type==SDL_EVENT_KEY_DOWN) switch(e.key.scancode){ case SDL_SCANCODE_LEFT: sel=(sel+2)%3; break; case SDL_SCANCODE_RIGHT: sel=(sel+1)%3; break; case SDL_SCANCODE_1: case SDL_SCANCODE_2: case SDL_SCANCODE_3: sel=(int)(e.key.scancode-SDL_SCANCODE_1); done=1; break; case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN: case SDL_SCANCODE_M: fx=can&&!fx; break; case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: done=1; break; case SDL_SCANCODE_ESCAPE: quit_game(0); break; default: break; }
                else if(e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch(e.gbutton.button){ case SDL_GAMEPAD_BUTTON_DPAD_LEFT: sel=(sel+2)%3; break; case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: sel=(sel+1)%3; break; case SDL_GAMEPAD_BUTTON_DPAD_UP: case SDL_GAMEPAD_BUTTON_DPAD_DOWN: case SDL_GAMEPAD_BUTTON_NORTH: fx=can&&!fx; break; case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: done=1; break; }
                else if(e.type==SDL_EVENT_MOUSE_MOTION||e.type==SDL_EVENT_MOUSE_BUTTON_DOWN){ int m=e.type==SDL_EVENT_MOUSE_MOTION; SDL_FPoint p={m?e.motion.x:e.button.x,m?e.motion.y:e.button.y}; if(!m&&p.y>=520&&p.y<580&&p.x>200&&p.x<760)fx=can&&!fx; for(int i=0;i<3;i++){ SDL_FRect b={box[i].x-20,box[i].y-20,box[i].w+40,box[i].h+90}; if(SDL_PointInRectFloat(&p,&b)){ sel=i; if(!m)done=1; } } }
            }
            SDL_SetRenderDrawColor(ren,0,0,0,255); SDL_RenderClear(ren); SDL_SetRenderDrawColor(ren,8,14,16,255); SDL_FRect bg={0,0,960,720}; SDL_RenderFillRect(ren,&bg);
            SDL_SetRenderDrawColor(ren,220,30,30,255); text(480,120,5,"WIPEOUT"); SDL_SetRenderDrawColor(ren,200,205,205,255); text(480,200,2,"SELECT SCREEN RATIO");
            for(int i=0;i<3;i++){ int on=i==sel; if(on){SDL_SetRenderDrawColor(ren,220,30,30,255);SDL_RenderFillRect(ren,&box[i]);} else SDL_SetRenderDrawColor(ren,95,105,105,255);
                for(float k=0;k<3;k++){ SDL_FRect b={box[i].x-k,box[i].y-k,box[i].w+2*k,box[i].h+2*k}; SDL_RenderRect(ren,&b); }
                float cx=box[i].x+box[i].w/2; SDL_SetRenderDrawColor(ren,on?255:150,on?255:160,on?255:160,255); text(cx,box[i].y+50,4,rt[i].name); text(cx,box[i].y+160,2,rt[i].sub); }
            SDL_SetRenderDrawColor(ren,110,120,120,255); text(480,620,2,"LEFT / RIGHT: RATIO    UP / DOWN: " FXKEY "    ENTER: START");
            SDL_FRect tg={240,525,480,50}; SDL_SetRenderDrawColor(ren,fx?220:95,fx?30:105,fx?30:105,255); SDL_RenderRect(ren,&tg); SDL_SetRenderDrawColor(ren,fx?255:150,fx?255:160,fx?255:160,255); text(480,542,2,!can?FXNAME ": N/A":fx?FXNAME ": ON":FXNAME ": OFF");
            SDL_RenderPresent(ren); SDL_Delay(16);
        }
        f=fopen("save/ratio","w"); if(f){fprintf(f,"%d\n",sel);fclose(f);} if(can&&(f=fopen("save/metalfx","w"))){fprintf(f,"%d\n",fx);fclose(f);}
        // swallow the confirming key so the game doesn't see its release
        SDL_FlushEvents(SDL_EVENT_KEY_DOWN,SDL_EVENT_KEY_UP); if(g)SDL_CloseGamepad(g);
    }
    ws_w=rt[sel].w; gfx_scale=fx?2:1; if(!win_full){ SDL_SetWindowSize(win,win_w?win_w:rt[sel].win,win_h?win_h:720); SDL_SetWindowPosition(win,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED); }
    SDL_SetRenderDrawColor(ren,0,0,0,255); SDL_SetRenderLogicalPresentation(ren,rt[sel].win,720,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STREAMING,ws_w*gfx_scale,200*gfx_scale); SDL_SetTextureScaleMode(tex,gfx_scale>1?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST); if(gfx_scale>1) metal=mfx_start(SDL_GetRenderMetalLayer(ren)); t0=now_ns(); return sel;
}
static void run_script(u64 t){
    u32 ms=(u32)((t-t0)/1000000); while(iev<nev&&evs[iev].ms<=ms){ struct ev*e=&evs[iev++];
        if(!strcmp(e->cmd,"down")||!strcmp(e->cmd,"up")) key(SDL_GetScancodeFromName(e->arg),e->cmd[0]=='d'); else if(!strcmp(e->cmd,"pad")){ int k=0; char d[8],b[32]; if(sscanf(e->arg,"%d %7s %31s",&k,d,b)==3&&k>=0&&k<4) { SDL_Joystick*j=SDL_GetJoystickFromID(vpads[k]); int dn=!strcmp(d,"down"),ax=SDL_GetGamepadAxisFromString(b); if(ax>=0)SDL_SetJoystickVirtualAxis(j,ax,dn?32767:-32768); else SDL_SetJoystickVirtualButton(j,SDL_GetGamepadButtonFromString(b),dn); } } else if(!strcmp(e->cmd,"shot"))shot(e->arg); else if(!strcmp(e->cmd,"peek")){u32 a=(u32)strtoul(e->arg,0,16);WARN("[%u] peek %x = %x\n",ms,a,r32(a));} else if(!strcmp(e->cmd,"mem")){FILE*f=fopen(e->arg,"wb");fwrite(M,1,0x2000000,f);fclose(f);} else if(!strcmp(e->cmd,"mshot")){ mfx_dump(e->arg); } else if(!strcmp(e->cmd,"pace")){ u32 n=vid_frames<1000?vid_frames:1000; n=n>300?300:n; double s=0,mx=0,var=0; for(u32 i=1;i<n;i++){ double d=(double)(vid_times[(vid_frames-i)&4095]-vid_times[(vid_frames-i-1)&4095])/1e6; s+=d; if(d>mx)mx=d; var+=(d-16.667)*(d-16.667);} WARN("pace: %.3f ms avg, %.2f max, rms dev %.2f\n",s/(n-1),mx,sqrt(var/(n-1))); } else if(!strcmp(e->cmd,"weapon"))w8(r32(0x48b104)+r32(0x480b64)*0xd8+0xa2,(u8)atoi(e->arg)); else if(!strcmp(e->cmd,"ai")){ u32 w=r32(0x494000+0x46c)+r32(0x480b64)*0xd8; w32(w+0xcc,0); w32(w+0xd4,0x11f8e0); } else if(!strcmp(e->cmd,"own")){ for(u32 i=0;i<20;i++){u32 w=r32(0x481fb4)+i*0x44; if((s16)r16(w)>0&&M[w+0x3f])w8(w+0x3d,1);} } else if(!strcmp(e->cmd,"quit")){WARN("script quit\n");quit_game(0);} else if(!strcmp(e->cmd,"trace")){WARN("trace:");for(int i=30;i>0;i--)WARN(" %x",c.trace[(c.ti-i)&255]);WARN("\n");} }
}
void vid_tick(u64 t){
    static u64 next; if(t<next)return; next=t-t%14268000ull+14268000ull; run_script(t);
    SDL_Event e; while(SDL_PollEvent(&e)) switch(e.type){
        case SDL_EVENT_QUIT: quit_game(0);
        case SDL_EVENT_KEY_DOWN: if(e.key.scancode==SDL_SCANCODE_RETURN&&(e.key.mod&(SDL_KMOD_ALT|SDL_KMOD_GUI))){ if(!e.key.repeat)fullscreen(!(SDL_GetWindowFlags(win)&SDL_WINDOW_FULLSCREEN)); break; } if(!e.key.repeat)key(e.key.scancode,1); break;
        case SDL_EVENT_KEY_UP: key(e.key.scancode,0); break;
        case SDL_EVENT_MOUSE_MOTION: mouse_dx+=(int)e.motion.xrel;mouse_dy+=(int)e.motion.yrel; mouse_x+=(int)e.motion.xrel; mouse_y+=(int)e.motion.yrel; mouse_x=mouse_x<0?0:mouse_x>639?639:mouse_x; mouse_y=mouse_y<0?0:mouse_y>199?199:mouse_y; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: mouse_btn|=e.button.button==1?1:2; break; case SDL_EVENT_MOUSE_BUTTON_UP: mouse_btn&=~(e.button.button==1?1:2); break; }
    pad_tick();
    if(t-presented<(gfx_front_ok&&pace_racing()?60000000ull:14000000ull))return; // 3D frames present themselves
    vid_present();
}
