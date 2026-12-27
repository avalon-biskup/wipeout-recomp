/* Wipeout XL: where its D3D.EXE keeps what the engine needs. */
#define RC_TITLE "Wipeout XL"
#define FN_MOVIE   f_00466fe0          /* (window, file name, ...) */
#define FN_CDCHECK f_00430899
#define CD_WRONG   0x48dcdc
#define JOY_ON     0xa6cd14            /* "joystick" in the options */
#define JOY_MAP    0xa63f50            /* its buttons, one mask each: see game_pad */
#define FN_RACE    f_0042b4f0          /* loads a track and runs the race on it */
#define FN_RACE0   f_0042b4f0_orig
#define FN_STEP    f_0040e080          /* shows a picture and counts the time since the last one: in menus, */
#define FN_STEP0   f_0040e080_orig
#define FN_RSTEP   f_0040e280          /* in races, */
#define FN_RSTEP0  f_0040e280_orig
#define FN_CLOCK   f_0040e370          /* and this starts the count */
#define FN_CLOCK0  f_0040e370_orig
#define CLOCK      0x48c99c            /* the time up to which it has counted */
