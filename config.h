#ifndef CONFIG_H
#define CONFIG_H

#include <X11/keysym.h>
#include <X11/XF86keysym.h>

// layout
static const unsigned int borderpx = 1;     // border width
static const unsigned int gappih   = 4;     // gap between windows
static const unsigned int gappoh   = 6;     // gap at screen edges
static const float mfact           = 0.55f; // master share of tiled area

// colors
static const char col_bg[]     = "#282828"; // bar background
static const char col_fg[]     = "#ebdbb2"; // empty tags, layout icon, and fallback bar text
static const char col_norm[]   = "#504945"; // unfocused window border
static const char col_sel[]    = "#fe8019"; // focused window border, active tag fill, and bar accent
static const char col_selfg[]  = "#282828"; // active tag text
static const char col_title[]  = "#b8bb26"; // focused window title text
static const char col_status[] = "#83a598"; // right-side system status text
static const char col_occ[]    = "#fabd2f"; // background tag with open windows

// bar
static const char font[]              = "monospace:size=10"; // Xft font (monospace TTF)
static const int bartop               = 1;     // 1 = top, 0 = bottom
static const unsigned int barpad      = 2;     // text padding
static const unsigned int barborder   = 1;     // accent line thickness
static const char icon_tile[]         = "[#]"; // tiled indicator
static const char icon_float[]        = "[~]"; // floating indicator
static const char *tagicons[]         = { "1", "2", "3", "4", "5", "6", "7", "8", "9" }; // workspace labels

// commands (defaults; a missing tool just does nothing)
static const char *termcmd[] = { "xterm", NULL };     // terminal
static const char *filecmd[] = { "pcmanfm", NULL };   // file manager
static const char *menucmd[] = { "dmenu_run", NULL }; // app launcher
static const char *volup[]   = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };  // volume up
static const char *voldown[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };  // volume down
static const char *volmute[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL }; // mute toggle
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL }; // brightness up
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL }; // brightness down

// keys
#define MOD Mod4Mask // super
static const Key keys[] = {
    // launch
    { MOD,              XK_Return, spawncmd,         {.v = termcmd} },
    { MOD,              XK_s,      spawncmd,         {.v = menucmd} },
    { MOD|ShiftMask,    XK_b,      spawncmd,         {.v = filecmd} },

    // window / session

    { MOD|ShiftMask,    XK_q,      killclient,       {0} }, // close window
    { MOD|ShiftMask,    XK_e,      quitwm,           {0} }, // QUIT wm
    { MOD,              XK_r,      reloadwm,         {0} }, // RELOAD wm

    // focus (also reaches floating windows)
    { MOD,              XK_Left,   focusdir,         {.i = 0} },
    { MOD,              XK_Right,  focusdir,         {.i = 1} },
    { MOD,              XK_Up,     focusdir,         {.i = 2} },
    { MOD,              XK_Down,   focusdir,         {.i = 3} },
    { MOD,              XK_Tab,    focusnext,        {.i = 1} },
    { MOD|ShiftMask,    XK_Tab,    focusnext,        {.i = -1} },

    // move (floating: nudge, tiled: swap with neighbour)
    { MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
    { MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
    { MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
    { MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

    // resize
    { MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
    { MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
    { MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
    { MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

    // layout
    { MOD,              XK_f,      togglefullscreen, {0} },
    { MOD,              XK_b,      togglebar,        {0} },
    { MOD,              XK_space,  togglefloating,   {0} },

    // monitors
    { MOD|Mod1Mask,           XK_Left,  focusmon, {.i = -1} },
    { MOD|Mod1Mask,           XK_Right, focusmon, {.i = 1} },
    { MOD|Mod1Mask|ShiftMask, XK_Left,  tagmon,   {.i = -1} },
    { MOD|Mod1Mask|ShiftMask, XK_Right, tagmon,   {.i = 1} },

    // media keys
    { 0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volup} },
    { 0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldown} },
    { 0, XF86XK_AudioMute,         spawncmd, {.v = volmute} },
    { 0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brup} },
    { 0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdown} },

    // tags (view)
    { MOD, XK_1, view, {.i = 0} }, { MOD, XK_2, view, {.i = 1} },
    { MOD, XK_3, view, {.i = 2} }, { MOD, XK_4, view, {.i = 3} },
    { MOD, XK_5, view, {.i = 4} }, { MOD, XK_6, view, {.i = 5} },
    { MOD, XK_7, view, {.i = 6} }, { MOD, XK_8, view, {.i = 7} },
    { MOD, XK_9, view, {.i = 8} },

    // tags (move focused window there)
    { MOD|ShiftMask, XK_1, tag, {.i = 0} }, { MOD|ShiftMask, XK_2, tag, {.i = 1} },
    { MOD|ShiftMask, XK_3, tag, {.i = 2} }, { MOD|ShiftMask, XK_4, tag, {.i = 3} },
    { MOD|ShiftMask, XK_5, tag, {.i = 4} }, { MOD|ShiftMask, XK_6, tag, {.i = 5} },
    { MOD|ShiftMask, XK_7, tag, {.i = 6} }, { MOD|ShiftMask, XK_8, tag, {.i = 7} },
    { MOD|ShiftMask, XK_9, tag, {.i = 8} },
};

#endif
