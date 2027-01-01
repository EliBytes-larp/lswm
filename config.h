#ifndef CONFIG_H
#define CONFIG_H
#include <X11/XF86keysym.h>
#include <X11/keysym.h>

/* Appearance */
static const unsigned int borderpx = 1;   /* border width in px (0 = none) */
static const unsigned int gappih = 4;     /* gap between windows */
static const unsigned int gappoh = 8;     /* gap at screen edge */
static const float mfact = 0.55f;         /* master area size */
static const int masterleft = 1;          /* master side (1 = left, 0 = right) */
static const int hoverfocus = 1;          /* focus follows mouse (1 = on, 0 = off) */

/* Colors */
static const char col_border_norm[] = "#444444"; /* unfocused window border */
static const char col_border_sel[]  = "#5f87af"; /* focused window border */
static const char col_barbg[]       = "#1c1c1c"; /* bar background */
static const char col_barfg[]       = "#bbbbbb"; /* bar normal text */
static const char col_tag_sel_bg[]  = "#5f87af"; /* selected tag background */
static const char col_tag_sel_fg[]  = "#1c1c1c"; /* selected tag text */
static const char col_status[]      = "#bbbbbb"; /* status/title text */
static const char col_accent[]      = "#5f87af"; /* bar accent line/indicator */

/* Bar */
static const char font[] = "monospace:size=10";  /* bar font */
static const char font_fallback1[] = "monospace"; /* fallback font 1 */
static const char font_fallback2[] = "fixed";     /* fallback font 2 */
static const int bar = 1;                        /* show bar (1 = yes, 0 = no) */
static const int bartop = 1;                     /* bar position (1 = top, 0 = bottom) */
static const unsigned int barpad = 2;            /* bar text padding */
static const unsigned int barlinepx = 1;         /* bar accent line thickness (0 = none) */
static const char *tagicons[] = {"1","2","3","4","5","6","7","8","9"}; /* tag labels */
static const char layout_tile[] = "[#]";  /* tiled layout icon */
static const char layout_mono[] = "[=]";  /* monocle layout icon */
static const char layout_float[] = "[~]"; /* floating layout icon */

/* Commands */
static const char *termcmd[] = {"xterm", NULL}; /* terminal */
static const char *menucmd[] = {"cast", NULL};  /* launcher */
static const char *lockcmd[] = {"xlock", NULL}; /* lock screen */
static const char *volupcmd[] = {"pactl","set-sink-volume","@DEFAULT_SINK@","+5%",NULL};        /* volume up */
static const char *voldowncmd[] = {"pactl","set-sink-volume","@DEFAULT_SINK@","-5%",NULL};      /* volume down */
static const char *volmutecmd[] = {"pactl","set-sink-mute","@DEFAULT_SINK@","toggle",NULL}    ; /* mute output */
static const char *micmutecmd[] = {"pactl","set-source-mute","@DEFAULT_SOURCE@","toggle",NULL}; /* mute mic */
static const char *brupcmd[] = {"brightnessctl","set","5%+",NULL};   /* brightness up */
static const char *brdowncmd[] = {"brightnessctl","set","5%-",NULL}; /* brightness down */

/* Keys */
#define MOD Mod4Mask
#define TAGKEYS(K,T) {MOD,K,view,{.i=T}},{MOD|ShiftMask,K,tag,{.i=T}}

static const Key keys[] = {
	{MOD, XK_Return, spawncmd, {.v = termcmd}},
	{MOD, XK_s,      spawncmd, {.v = menucmd}},
	{MOD, XK_l,      spawncmd, {.v = lockcmd}},

	{MOD|ShiftMask, XK_q, killclient, {0}},
	{MOD|ShiftMask, XK_e, quitwm,     {0}},
	{MOD,           XK_r, reloadwm,   {0}},

	{MOD, XK_Left,  focusdir, {.i = 0}},
	{MOD, XK_Right, focusdir, {.i = 1}},
	{MOD, XK_Up,    focusdir, {.i = 2}},
	{MOD, XK_Down,  focusdir, {.i = 3}},

	{MOD|ShiftMask, XK_Left,  movewindir, {.i = 0}},
	{MOD|ShiftMask, XK_Right, movewindir, {.i = 1}},
	{MOD|ShiftMask, XK_Up,    movewindir, {.i = 2}},
	{MOD|ShiftMask, XK_Down,  movewindir, {.i = 3}},

	{MOD|ControlMask, XK_Left,  resizewin, {.i = 0}},
	{MOD|ControlMask, XK_Right, resizewin, {.i = 1}},
	{MOD|ControlMask, XK_Up,    resizewin, {.i = 2}},
	{MOD|ControlMask, XK_Down,  resizewin, {.i = 3}},

	{MOD|Mod1Mask, XK_Left,  togglemaster, {0}},
	{MOD|Mod1Mask, XK_Right, togglemaster, {0}},

	{MOD, XK_space, togglefloating,   {0}},
	{MOD, XK_f,     togglefullscreen, {0}},
	{MOD, XK_b,     togglebar,        {0}},
	{MOD, XK_w,     togglelayout,     {0}},

	{0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volupcmd}},
	{0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldowncmd}},
	{0, XF86XK_AudioMute,         spawncmd, {.v = volmutecmd}},
	{0, XF86XK_AudioMicMute,      spawncmd, {.v = micmutecmd}},
	{0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brupcmd}},
	{0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdowncmd}},

	TAGKEYS(XK_1, 0),
	TAGKEYS(XK_2, 1),
	TAGKEYS(XK_3, 2),
	TAGKEYS(XK_4, 3),
	TAGKEYS(XK_5, 4),
	TAGKEYS(XK_6, 5),
	TAGKEYS(XK_7, 6),
	TAGKEYS(XK_8, 7),
	TAGKEYS(XK_9, 8),
};
#endif
