#ifndef CONFIG_H
#define CONFIG_H

#include <X11/XF86keysym.h>
#include <X11/keysym.h>

/* Appearance */
static const unsigned int borderpx  = 1;    /* window border width (px) */
static const unsigned int gappih    = 6;    /* inner gap between tiled windows (px) */
static const unsigned int gappoh    = 8;    /* outer gap at screen edges (px) */
static const float        mfact     = 0.55f;/* master area size (0.10 .. 0.90) */

/* Colors (hex #RRGGBB) */
static const char col_norm[]   = "#444444"; /* unfocused window border */
static const char col_sel[]    = "#4c7899"; /* focused border / bar accent */
static const char col_bg[]     = "#222222"; /* bar background */
static const char col_fg[]     = "#bbbbbb"; /* normal bar text */
static const char col_selfg[]  = "#eeeeee"; /* selected tag text */
static const char col_status[] = "#bbbbbb"; /* status/title text */
static const char col_occ[]    = "#4c7899"; /* occupied-tag indicator */

/* Bar */
static const char font[]            = "monospace:size=10"; /* Xft font */
static const int  bar               = 1; /* 1 = show bar, 0 = hide */
static const int  bartop            = 1; /* 1 = top, 0 = bottom */
static const unsigned int barpad    = 2; /* bar text padding (px) */
static const unsigned int barborder = 1; /* bar bottom/top accent line (px) */

/* Tags and layout icons */
static const char icon_tile[]  = "[#]"; /* tiled layout */
static const char icon_float[] = "[~]"; /* floating window indicator */
static const char icon_mono[]  = "[+]"; /* monocle layout */
static const char *tagicons[]  = { "1","2","3","4","5","6","7","8","9" };

/* Focus behavior */
static const int hoverfocus = 1; /* 1 = focus follows mouse, 0 = click to focus */

/* Commands */
static const char *termcmd[] = { "xterm", NULL };
static const char *menucmd[] = { "dmenu_run", NULL };

/* Keybindings: Mod4 is the Super/Windows key. */
#define MOD Mod4Mask
static const Key keys[] = {
	/* modifier,            key,        function,        argument */
	{ MOD,                  XK_Return,  spawncmd,        { .v = termcmd } }, /* terminal */
	{ MOD,                  XK_p,       spawncmd,        { .v = menucmd } }, /* launcher */
	{ MOD,                  XK_q,       killclient,      { 0 } },            /* close focused window */
	{ MOD|ShiftMask,        XK_q,       quitwm,          { 0 } },            /* quit wm */
	{ MOD|ShiftMask,        XK_r,       reloadwm,        { 0 } },            /* reload wm */

	/* Focus / move / resize */
	{ MOD,                  XK_j,       focusnext,       { .i = +1 } },
	{ MOD,                  XK_k,       focusnext,       { .i = -1 } },
	{ MOD,                  XK_Left,    focusdir,        { .i = 0 } },
	{ MOD,                  XK_Right,   focusdir,        { .i = 1 } },
	{ MOD,                  XK_Up,      focusdir,        { .i = 2 } },
	{ MOD,                  XK_Down,    focusdir,        { .i = 3 } },
	{ MOD|ShiftMask,        XK_Left,    movewindir,      { .i = 0 } },
	{ MOD|ShiftMask,        XK_Right,   movewindir,      { .i = 1 } },
	{ MOD|ShiftMask,        XK_Up,      movewindir,      { .i = 2 } },
	{ MOD|ShiftMask,        XK_Down,    movewindir,      { .i = 3 } },
	{ MOD|ControlMask,      XK_Left,    resizewin,       { .i = 0 } },
	{ MOD|ControlMask,      XK_Right,   resizewin,       { .i = 1 } },
	{ MOD|ControlMask,      XK_Up,      resizewin,       { .i = 2 } },
	{ MOD|ControlMask,      XK_Down,    resizewin,       { .i = 3 } },

	/* Layout / state */
	{ MOD,                  XK_space,   togglefloating,  { 0 } },
	{ MOD,                  XK_f,       togglefullscreen,{ 0 } },
	{ MOD,                  XK_b,       togglebar,       { 0 } },
	{ MOD,                  XK_m,       togglelayout,    { 0 } }, /* tile/monocle */

	/* Monitors */
	{ MOD,                  XK_comma,   focusmon,        { .i = -1 } },
	{ MOD,                  XK_period,  focusmon,        { .i = +1 } },
	{ MOD|ShiftMask,        XK_comma,   tagmon,          { .i = -1 } },
	{ MOD|ShiftMask,        XK_period,  tagmon,          { .i = +1 } },

	/* Workspaces: view tag / move focused window to tag */
	{ MOD, XK_1, view, {.i=0} }, { MOD, XK_2, view, {.i=1} }, { MOD, XK_3, view, {.i=2} },
	{ MOD, XK_4, view, {.i=3} }, { MOD, XK_5, view, {.i=4} }, { MOD, XK_6, view, {.i=5} },
	{ MOD, XK_7, view, {.i=6} }, { MOD, XK_8, view, {.i=7} }, { MOD, XK_9, view, {.i=8} },
	{ MOD|ShiftMask, XK_1, tag, {.i=0} }, { MOD|ShiftMask, XK_2, tag, {.i=1} }, { MOD|ShiftMask, XK_3, tag, {.i=2} },
	{ MOD|ShiftMask, XK_4, tag, {.i=3} }, { MOD|ShiftMask, XK_5, tag, {.i=4} }, { MOD|ShiftMask, XK_6, tag, {.i=5} },
	{ MOD|ShiftMask, XK_7, tag, {.i=6} }, { MOD|ShiftMask, XK_8, tag, {.i=7} }, { MOD|ShiftMask, XK_9, tag, {.i=8} },
};

#endif
