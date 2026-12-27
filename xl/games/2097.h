/* Wipeout 2097: where D3D.EXE keeps what the engine needs. */
#define RC_TITLE "Wipeout 2097"
#define FN_MOVIE   f_00466ff0          /* (window, file name, ...) */
#define FN_CDCHECK f_0041dd09
#define CD_WRONG   0x48f44c
#define JOY_ON     0xa2f044            /* "joystick" in the options */
#define JOY_MAP    0xa26280            /* its buttons, one mask each: see game_pad */
#define FN_RACE    f_0041aeb0          /* loads a track and runs the race on it */
#define FN_RACE0   f_0041aeb0_orig
#define FN_STEP    f_00407e70          /* shows a picture and counts the time since the last one: in menus, */
#define FN_STEP0   f_00407e70_orig
#define FN_RSTEP   f_00408070          /* in races, */
#define FN_RSTEP0  f_00408070_orig
#define FN_CLOCK   f_00408160          /* and this starts the count */
#define FN_CLOCK0  f_00408160_orig
#define CLOCK      0x48a15c            /* the time up to which it has counted */
