#ifndef CONFIG_H
#define CONFIG_H

#include <X11/keysym.h>
#include <X11/XF86keysym.h>

/*
 * lswm config
 * Edit values here, then rebuild (`make clean && make`).
 * Commands use execvp, so PATH is searched; missing programs just fail silently.
 */

/* Layout
 * borderpx: pixel width of window borders (0 disables borders).
 * gappih:   inner gap between tiled windows (pixels).
 * gappoh:   outer gap between windows and screen edges (pixels).
 * mfact:    master area share for tiling (0.1..0.9). */
static const unsigned int borderpx = 1;
static const unsigned int gappih   = 4;
static const unsigned int gappoh   = 6;
static const float mfact           = 0.55f;

/* Colors (hex #RRGGBB)
 * col_norm:   border color for unfocused windows.
 * col_sel:    border color for focused window and bar accent.
 * col_bg/fg:  bar background and default text.
 * col_selfg:  text color for the selected tag.
 * col_title:  focused window title color in the bar.
 * col_status: status text color (from root window name / xsetroot -name).
 * col_occ:    marker color for tags that contain windows. */
static const char col_bg[]     = "#282828";
static const char col_fg[]     = "#ebdbb2";
static const char col_norm[]   = "#504945";
static const char col_sel[]    = "#fe8019";
static const char col_selfg[]  = "#282828";
static const char col_title[]  = "#b8bb26";
static const char col_status[] = "#83a598";
static const char col_occ[]    = "#fabd2f";

/* Bar
 * font:      Xft font name. Falls back to monospace/fixed if unavailable.
 * bartop:    1 places the bar at top, 0 at bottom.
 * barpad:    horizontal text padding inside bar items (pixels).
 * barborder: thickness of the accent line on the bar edge (pixels).
 * icon_*:    layout indicators shown in the bar.
 * tagicons:  labels for the 9 workspaces/tags. */
static const char font[]            = "monospace:size=10";
static const int bartop             = 1;
static const unsigned int barpad    = 2;
static const unsigned int barborder = 1;
static const char icon_tile[]       = "[#]";
static const char icon_float[]      = "[~]";
static const char icon_mono[]       = "[M]";
static const char *tagicons[]       = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };

/* Commands
 * Each command is a NULL-terminated argv array passed to execvp().
 * Use "sh", "-c", "..." when you need shell features. */
static const char *termcmd[] = { "xterm", NULL };
static const char *filecmd[] = { "pcmanfm", NULL };
static const char *menucmd[] = { "dmenu_run", NULL };
static const char *volup[]   = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };
static const char *voldown[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };
static const char *volmute[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };

/* Keys
 * MOD is the main modifier (Mod4Mask = Super/Win).
 * Actions: spawncmd, killclient, quitwm, reloadwm, focusdir/focusnext,
 * movewindir, resizewin, togglefloating, togglefullscreen, togglebar,
 * togglelayout, focusmon, tagmon, view, tag.
 * Directions for focus/move/resize: 0=left 1=right 2=up 3=down. */
#define MOD Mod4Mask
static const Key keys[] = {
    /* launch */
    { MOD,              XK_Return, spawncmd,         {.v = termcmd} },
    { MOD,              XK_s,      spawncmd,         {.v = menucmd} },
    { MOD|ShiftMask,    XK_b,      spawncmd,         {.v = filecmd} },

    /* window / session */
    { MOD|ShiftMask,    XK_q,      killclient,       {0} }, /* close focused window */
    { MOD|ShiftMask,    XK_e,      quitwm,           {0} }, /* exit lswm */
    { MOD,              XK_r,      reloadwm,         {0} }, /* reload lswm binary */

    /* focus (directional; falls back so focus always moves when possible) */
    { MOD,              XK_Left,   focusdir,         {.i = 0} },
    { MOD,              XK_Right,  focusdir,         {.i = 1} },
    { MOD,              XK_Up,     focusdir,         {.i = 2} },
    { MOD,              XK_Down,   focusdir,         {.i = 3} },
    { MOD,              XK_Tab,    focusnext,        {.i = 1} },
    { MOD|ShiftMask,    XK_Tab,    focusnext,        {.i = -1} },

    /* move (tiled: swap with neighbor; floating: nudge) */
    { MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
    { MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
    { MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
    { MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

    /* resize (tiled: master/stack size; floating: window size) */
    { MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
    { MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
    { MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
    { MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

    /* layout */
    { MOD,              XK_f,      togglefullscreen, {0} },
    { MOD,              XK_b,      togglebar,        {0} },
    { MOD,              XK_space,  togglefloating,   {0} },
    { MOD,              XK_m,      togglelayout,     {0} }, /* cycle: tile / monocle / float */

    /* monitors */
    { MOD|Mod1Mask,           XK_Left,  focusmon, {.i = -1} },
    { MOD|Mod1Mask,           XK_Right, focusmon, {.i = 1} },
    { MOD|Mod1Mask|ShiftMask, XK_Left,  tagmon,   {.i = -1} },
    { MOD|Mod1Mask|ShiftMask, XK_Right, tagmon,   {.i = 1} },

    /* media keys */
    { 0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volup} },
    { 0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldown} },
    { 0, XF86XK_AudioMute,         spawncmd, {.v = volmute} },
    { 0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brup} },
    { 0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdown} },

    /* tags: view */
    { MOD, XK_1, view, {.i = 0} }, { MOD, XK_2, view, {.i = 1} },
    { MOD, XK_3, view, {.i = 2} }, { MOD, XK_4, view, {.i = 3} },
    { MOD, XK_5, view, {.i = 4} }, { MOD, XK_6, view, {.i = 5} },
    { MOD, XK_7, view, {.i = 6} }, { MOD, XK_8, view, {.i = 7} },
    { MOD, XK_9, view, {.i = 8} },

    /* tags: move focused window */
    { MOD|ShiftMask, XK_1, tag, {.i = 0} }, { MOD|ShiftMask, XK_2, tag, {.i = 1} },
    { MOD|ShiftMask, XK_3, tag, {.i = 2} }, { MOD|ShiftMask, XK_4, tag, {.i = 3} },
    { MOD|ShiftMask, XK_5, tag, {.i = 4} }, { MOD|ShiftMask, XK_6, tag, {.i = 5} },
    { MOD|ShiftMask, XK_7, tag, {.i = 6} }, { MOD|ShiftMask, XK_8, tag, {.i = 7} },
    { MOD|ShiftMask, XK_9, tag, {.i = 8} },
};

#endif
