/* DirectSound effects and the music of the CD (trackNN.cdda: 44.1 kHz stereo, as on the disc), mixed into one stream. */
#include "runtime.h"
#include <SDL3/SDL.h>
#define RATE 44100
static SDL_AudioStream *dev; static u32 n_plays; static float peak_fx, peak_mus; static FILE *rec;     /* tests: RC_WAV=file keeps the sound, 32-bit float */
#define LOCK SDL_LockAudioStream(dev)
#define UNLOCK SDL_UnlockAudioStream(dev)
typedef struct { int used, playing, loop, ch, bits, rate; u32 mem, size, obj; double pos; int vol, pan, freq; float pl, pr; } sbuf;
static sbuf bufs[1024]; static int nbuf;
static sbuf *SB(u32 o) { return &bufs[DATA(o)]; }
static void regain(sbuf *b) { float g = powf(10.f, (float)b->vol/2000.f), l = 1, r = 1; if (b->pan > 0) l = powf(10.f, (float)-b->pan/2000.f); else if (b->pan < 0) r = powf(10.f, (float)b->pan/2000.f); b->pl = g*l; b->pr = g*r; }
static float sample(sbuf *b, u32 frame, int ch) {
    u32 p = b->mem + (frame*(u32)b->ch + (u32)(b->ch > 1 ? ch : 0))*(u32)(b->bits/8);
    return b->bits == 8 ? ((float)g_mem[p] - 128)/128 : (float)(s16)L16(g_mem, p)/32768; }
/* ---- CD music */
static struct { FILE *f; int playing, notify, ended; u32 track; u64 left; } mus; static float mus_vol = 1;
static u64 track_size(u32 t, char *path) { char p[1200]; snprintf(p, sizeof p, "%s/music/track%02u.cdda", opt.root, t); if (path) strcpy(path, p); FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f); return n > 0 ? (u64)n/2352 : 0; }
static u32 ntracks(void) { static u32 n; if (!n) { n = 1; while (n < 99 && track_size(n + 1, 0)) n++; } return n; }
static void music_stop(void) { if (dev) LOCK; if (mus.f) fclose(mus.f); mus.f = 0; mus.playing = mus.ended = 0; if (dev) UNLOCK; }
static int music_play(u32 t, int notify) { char p[1200]; u64 n = track_size(t, p); music_stop(); if (!n) { fprintf(stderr, "music: no track %u\n", t); return 0; } if (g_verbose) fprintf(stderr, "music track %u\n", t);
    FILE *f = fopen(p, "rb"); LOCK; mus.f = f; mus.track = t; mus.left = n*588; mus.notify = notify; mus.playing = 1; UNLOCK; return 1; }
void sound_poll(void) { if (mus.ended) { mus.ended = 0; if (mus.notify) post_msg(0x3b9, 1, 1); } }
static int audio_open(void);
/* The sound of a film: all of it, 44.1 kHz stereo; it is freed by the next call. */
static s16 *film; static u32 film_n, film_at;
void sound_film(s16 *pcm, u32 frames) { if (pcm && !audio_open()) { free(pcm); return; } if (!dev) return; LOCK; free(film); film = pcm; film_n = frames; film_at = 0; UNLOCK; }
/* The films of the discs have no sound, and the game stops its music for them: the first track of the disc is played instead. */
void sound_film_music(int on) { if (!on) music_stop(); else if (track_size(2, 0) && audio_open()) music_play(2, 0); }
static void mix(float *a, int n) {
    memset(a, 0, (size_t)n*8);
    for (int k = 0; k < nbuf; k++) { sbuf *b = &bufs[k]; if (!b->used || !b->playing) continue;
        u32 fr = b->size/(u32)(b->ch*b->bits/8); double st = (double)(b->freq ? b->freq : b->rate)/RATE; if (!fr) { b->playing = 0; continue; }
        for (int i = 0; i < n; i++) {
            if (b->pos >= fr) { if (!b->loop) { b->playing = 0; b->pos = 0; break; } b->pos = fmod(b->pos, fr); }
            u32 q = (u32)b->pos, q2 = q + 1 < fr ? q + 1 : b->loop ? 0 : q; float t = (float)(b->pos - q);
            float L = sample(b, q, 0)*(1 - t) + sample(b, q2, 0)*t, R = b->ch > 1 ? sample(b, q, 1)*(1 - t) + sample(b, q2, 1)*t : L;
            a[2*i] += L*b->pl; a[2*i+1] += R*b->pr; if (fabsf(a[2*i]) > peak_fx) peak_fx = fabsf(a[2*i]); b->pos += st; } }
    if (mus.playing) { static s16 t[2*2048]; size_t want = (u64)n < mus.left ? (size_t)n : (size_t)mus.left, got = fread(t, 4, want, mus.f); mus.left -= got;
        for (size_t i = 0; i < got*2; i++) { float v = (float)t[i]/32768*mus_vol; a[i] += v; if (fabsf(v) > peak_mus) peak_mus = fabsf(v); }
        if (!mus.left || got < want) { mus.playing = 0; mus.ended = 1; } }
    for (int i = 0; i < n && film_at < film_n; i++, film_at++) { a[2*i] += (float)film[2*film_at]/32768; a[2*i+1] += (float)film[2*film_at+1]/32768; }
    for (int i = 0; i < 2*n; i++) { float v = a[i]*.7f, q = fabsf(v); a[i] = q > .8f ? copysignf(.8f + .2f*tanhf((q - .8f)*5), v) : v; }      /* the game's effects alone can fill the range */
}
static void SDLCALL feed(void *u, SDL_AudioStream *s, int need, int total) { (void)u; (void)total; static float a[2*2048]; while (need > 0) { int n = need/8 + 1; if (n > 2048) n = 2048; mix(a, n); if (rec) fwrite(a, 8, (size_t)n, rec); SDL_PutAudioStreamData(s, a, n*8); need -= n*8; } }
static int audio_open(void) {
    if (dev) return 1; if (opt.script) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024"); SDL_AudioSpec want = {SDL_AUDIO_F32, 2, RATE};
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO) || !(dev = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, feed, 0))) {
        fprintf(stderr, "no audio: %s\n", SDL_GetError()); SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"); SDL_QuitSubSystem(SDL_INIT_AUDIO); if (!SDL_InitSubSystem(SDL_INIT_AUDIO) || !(dev = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, feed, 0))) return 0; }
    const char *r = getenv("RC_WAV"); if (r) rec = fopen(r, "wb");
    SDL_ResumeAudioStreamDevice(dev); return 1; }
void sound_done(void) { if (g_verbose) fprintf(stderr, "audio: %u effects played, effect peak %.3f, music peak %.3f\n", n_plays, peak_fx, peak_mus); if (dev) SDL_DestroyAudioStream(dev); dev = 0; if (rec) fclose(rec); }
extern const api b_m[], ds_m[];
API(DirectSoundCreate) { U if (!audio_open()) return 0x88780078u; W32(m, a[1], com_new("IDirectSound", ds_m, 11, 0)); return 0; }
/* "No driver of its own" (0x20) makes the games give each effect a buffer. They would else mix the effects themselves, a twentieth of a second ahead in a buffer that repeats, and be heard over and over whenever a picture comes late. */
API(ds_GetCaps) { U u32 n = L32(m, a[1]); memset(m + a[1] + 4, 0, n - 4); W32(m, a[1] + 4, 0xf7f); W32(m, a[1] + 8, 100); W32(m, a[1] + 12, 100000); W32(m, a[1] + 16, 1); return 0; }
API(release) { U u32 r = L32(m, a[0] + 8); if (r) W32(m, a[0] + 8, --r); return r; }
static int free_buf(void) { int k = 0; while (k < nbuf && bufs[k].used) k++; return k < 1024 ? k : -1; }
API(ds_CreateSoundBuffer) { U u32 d = a[1], fl = L32(m, d+4), wf = L32(m, d+16); int k = free_buf();
    if (k < 0) return 0x8007000eu;
    sbuf b = {.used = 1}; b.ch = 2; b.bits = 16; b.rate = RATE;
    if (!(fl & 1)) { if (!wf || L16(m, wf) != 1) return 0x88780064u; b.ch = L16(m, wf+2); b.rate = (int)L32(m, wf+4); b.bits = L16(m, wf+14); b.size = L32(m, d+8);
        if (b.ch < 1 || b.ch > 2 || (b.bits != 8 && b.bits != 16) || b.rate < 100 || !b.size) return 0x88780064u; b.mem = heap_alloc(b.size, 1); if (!b.mem) return 0x8007000eu; }
    b.obj = com_new("IDirectSoundBuffer", b_m, 21, (u32)k); regain(&b); W32(m, a[2], b.obj);
    LOCK; bufs[k] = b; if (k == nbuf) nbuf++; UNLOCK; return 0; }
/* A copy shares the sound; its memory is given back only with the original, which the game keeps. */
API(ds_Duplicate) { U int k = free_buf(); if (k < 0) return 0x8007000eu; sbuf b = *SB(a[1]); b.playing = 0; b.pos = 0; b.obj = com_new("IDirectSoundBuffer", b_m, 21, (u32)k); b.used = 2; W32(m, a[2], b.obj); LOCK; bufs[k] = b; if (k == nbuf) nbuf++; UNLOCK; return 0; }
const api ds_m[11] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"CreateSoundBuffer",4,api_ds_CreateSoundBuffer},{"GetCaps",2,api_ds_GetCaps},{"DuplicateSoundBuffer",3,api_ds_Duplicate},
    {"SetCooperativeLevel",3,api_ok},{"Compact",1,api_ok},{"GetSpeakerConfig"},{"SetSpeakerConfig",2,api_ok},{"Initialize",2,api_ok} };
API(b_Release) { U u32 r = L32(m, a[0] + 8); if (r) W32(m, a[0] + 8, --r); sbuf *b = SB(a[0]); if (r || !b->used) return r; int own = b->used == 1; LOCK; b->used = b->playing = 0; UNLOCK; if (own && b->mem) { for (int k = 0; k < nbuf; k++) if (bufs[k].used && bufs[k].mem == b->mem) own = 0; if (own) heap_free(b->mem); } b->mem = 0; return 0; }
API(b_GetCaps) { U sbuf *b = SB(a[0]); W32(m, a[1] + 4, 0xe2); W32(m, a[1] + 8, b->size); W32(m, a[1] + 12, 0); W32(m, a[1] + 16, 0); return 0; }
API(b_GetPos) { U sbuf *b = SB(a[0]); u32 fr = (u32)(b->ch*b->bits/8), p = (u32)b->pos*fr; if (a[1]) W32(m, a[1], p); if (a[2]) W32(m, a[2], b->size ? (p + 1024*fr) % b->size : 0); return 0; }
API(b_GetFormat) { U sbuf *b = SB(a[0]); u32 al = (u32)(b->ch*b->bits/8); if (a[1] && a[2] >= 16) { W16(m, a[1], 1); W16(m, a[1]+2, (u16)b->ch); W32(m, a[1]+4, (u32)b->rate); W32(m, a[1]+8, (u32)b->rate*al); W16(m, a[1]+12, (u16)al); W16(m, a[1]+14, (u16)b->bits); if (a[2] >= 18) W16(m, a[1]+16, 0); } if (a[3]) W32(m, a[3], 18); return 0; }
API(b_GetVolume) { U W32(m, a[1], (u32)SB(a[0])->vol); return 0; }
API(b_GetPan) { U W32(m, a[1], (u32)SB(a[0])->pan); return 0; }
API(b_GetFreq) { U sbuf *b = SB(a[0]); W32(m, a[1], (u32)(b->freq ? b->freq : b->rate)); return 0; }
API(b_GetStatus) { U sbuf *b = SB(a[0]); W32(m, a[1], b->playing ? (b->loop ? 5 : 1) : 0); return 0; }
API(b_Lock) { U sbuf *b = SB(a[0]); u32 off = a[1], n = a[2]; if (a[7] & 2) { off = 0; n = b->size; } if (off >= b->size || n > b->size) return 0x80070057u;
    u32 n1 = n > b->size - off ? b->size - off : n; W32(m, a[3], b->mem + off); W32(m, a[4], n1); if (a[5]) W32(m, a[5], n > n1 ? b->mem : 0); if (a[6]) W32(m, a[6], n - n1); return 0; }
API(b_Play) { U sbuf *b = SB(a[0]); if (!b->mem) return 0; LOCK; b->playing = 1; b->loop = a[3] & 1; UNLOCK; n_plays++; return 0; }
API(b_Stop) { U LOCK; SB(a[0])->playing = 0; UNLOCK; return 0; }
API(b_SetPos) { U sbuf *b = SB(a[0]); LOCK; b->pos = (double)(a[1]/(u32)(b->ch*b->bits/8)); UNLOCK; return 0; }
API(b_SetVolume) { U sbuf *b = SB(a[0]); int v = (s32)a[1]; LOCK; b->vol = v > 0 ? 0 : v < -10000 ? -10000 : v; regain(b); UNLOCK; return 0; }
API(b_SetPan) { U sbuf *b = SB(a[0]); LOCK; b->pan = (s32)a[1]; regain(b); UNLOCK; return 0; }
API(b_SetFreq) { U SB(a[0])->freq = (int)a[1]; return 0; }
const api b_m[21] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_b_Release},{"GetCaps",2,api_b_GetCaps},{"GetCurrentPosition",3,api_b_GetPos},{"GetFormat",4,api_b_GetFormat},{"GetVolume",2,api_b_GetVolume},{"GetPan",2,api_b_GetPan},{"GetFrequency",2,api_b_GetFreq},
    {"GetStatus",2,api_b_GetStatus},{"Initialize"},{"Lock",8,api_b_Lock},{"Play",4,api_b_Play},{"SetCurrentPosition",2,api_b_SetPos},{"SetFormat",2,api_ok},{"SetVolume",2,api_b_SetVolume},
    {"SetPan",2,api_b_SetPan},{"SetFrequency",2,api_b_SetFreq},{"Stop",1,api_b_Stop},{"Unlock",5,api_ok},{"Restore",1,api_ok} };

/* ---- the CD drive: track 1 holds the game's files, the others the music. The ATI edition plays by minutes and seconds instead of tracks:
   for it track N starts at minute N, which its play command hands back in the place of the track number. */
static int by_time, paused;
API(mciSendCommandA) { U u32 p = a[3]; if (g_verbose > 1) fprintf(stderr, "mci %x %x\n", a[1], a[2]);
    switch (a[1]) {
    case 0x803: if (!audio_open()) return 263; W32(m, p + 4, 1); return 0;
    case 0x804: return 0;
    case 0x80d: if (a[2] & 0x400) by_time = L32(m, p + 4) == 2; return 0;
    case 0x809: if (by_time) { if (mus.playing) { LOCK; mus.playing = 0; paused = 1; UNLOCK; } return 0; }      /* fallthrough */
    case 0x808: paused = 0; music_stop(); return 0;
    case 0x855: if (paused) { LOCK; mus.playing = 1; paused = 0; UNLOCK; } return 0;
    case 0x806: paused = 0; return music_play(a[2] & 4 ? L32(m, p + 4) & 255 : 2, a[2] & 1) ? 0 : 282;
    case 0x814: { u32 item = L32(m, p + 8), t = L32(m, p + 12), r = 0;
        if (item == 3) r = ntracks(); else if (item == 4) r = mus.playing ? 526 : paused ? 529 : 525; else if (by_time && item == 2) r = t; else if (by_time && item == 1) { u32 n = (u32)track_size(t, 0)/75; r = n/60 | (n % 60) << 8; } else if (item == 5 || item == 7) r = 1; else if (item == 8) r = mus.track; else if (item == 0x4001) r = t > 1 ? 1088 : 1089;
        W32(m, p + 4, r); return 0; }
    default: if (g_verbose) fprintf(stderr, "mci command %x ignored\n", a[1]); return 0; } }
API(auxGetDevCapsA) { U memset(m + a[1], 0, a[2]); strcpy(STR(a[1] + 8), "CD"); W16(m, a[1] + 40, 1); W32(m, a[1] + 44, 3); return 0; }
API(auxSetVolume) { U mus_vol = (float)(a[1] & 0xffff)/65535; return 0; }
API(auxGetVolume) { U W32(m, a[1], (u32)(mus_vol*65535)*0x10001u); return 0; }
const api sound_apis[] = { E(DirectSoundCreate,3) E(mciSendCommandA,4) E(auxGetDevCapsA,3) E(auxSetVolume,2) E(auxGetVolume,2) {"auxGetNumDevs",0,api_one},{0} };
