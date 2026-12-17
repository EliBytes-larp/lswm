#ifndef CONFIG_H
#define CONFIG_H

#include <X11/keysym.h>
#include <X11/XF86keysym.h>

// appearance & layout
static const unsigned int borderpx = 2;    // window border width
static const unsigned int gappih   = 8;    // inner gap between windows
static const unsigned int gappoh   = 8;    // outer gap to screen edge
static const float mfact           = 0.55f;// master area size ratio

// colors
static const char col_norm[]       = "#222222"; // unfocused border
static const char col_sel[]        = "#005577"; // focused border
static const char col_bg[]         = "#1a1a1a"; // background

// commands
static const char *termcmd[] = { "xterm", NULL };
static const char *menucmd[] = { "dmenu_run", NULL };

static const char *volup[]   = { "sh", "-c", "pactl set-sink-volume @DEFAULT_SINK@ +5%", NULL };
static const char *voldown[] = { "sh", "-c", "pactl set-sink-volume @DEFAULT_SINK@ -5%", NULL };
static const char *volmute[] = { "sh", "-c", "pactl set-sink-mute @DEFAULT_SINK@ toggle", NULL };

static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };

// keybindings (Mod4 = Super)
#define MOD Mod4Mask
static const Key keys[] = {
    // apps & session
    { MOD,              XK_Return, spawncmd,         {.v = termcmd} },
    { MOD,              XK_s,      spawncmd,         {.v = menucmd} },
    { MOD|ShiftMask,    XK_q,      killclient,       {0} }, // close window
    { MOD|ShiftMask,    XK_e,      quitwm,           {0} }, // exit wm

    // focus, move, resize (0:Left, 1:Right, 2:Up, 3:Down)
    { MOD,              XK_Left,   focusdir,         {.i = 0} },
    { MOD,              XK_Right,  focusdir,         {.i = 1} },
    { MOD,              XK_Up,     focusdir,         {.i = 2} },
    { MOD,              XK_Down,   focusdir,         {.i = 3} },

    { MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
    { MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
    { MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
    { MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

    { MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
    { MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
    { MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
    { MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

    // window state
    { MOD,              XK_f,      togglefullscreen, {0} },
    { MOD,              XK_space,  togglefloating,   {0} },

    // multi-monitor
    { MOD|Mod1Mask,           XK_Left,  focusmonprev, {0} },
    { MOD|Mod1Mask,           XK_Right, focusmonnext, {0} },
    { MOD|Mod1Mask|ShiftMask, XK_Left,  tagmonprev,   {0} },
    { MOD|Mod1Mask|ShiftMask, XK_Right, tagmonnext,   {0} },

    // media & brightness
    { 0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volup} },
    { 0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldown} },
    { 0, XF86XK_AudioMute,         spawncmd, {.v = volmute} },
    { 0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brup} },
    { 0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdown} },

    // workspaces (switch: Mod+1..9 | move window: Mod+Shift+1..9)
    { MOD,              XK_1, view, {.i = 0} },
    { MOD,              XK_2, view, {.i = 1} },
    { MOD,              XK_3, view, {.i = 2} },
    { MOD,              XK_4, view, {.i = 3} },
    { MOD,              XK_5, view, {.i = 4} },
    { MOD,              XK_6, view, {.i = 5} },
    { MOD,              XK_7, view, {.i = 6} },
    { MOD,              XK_8, view, {.i = 7} },
    { MOD,              XK_9, view, {.i = 8} },

    { MOD|ShiftMask,    XK_1, tag,  {.i = 0} },
    { MOD|ShiftMask,    XK_2, tag,  {.i = 1} },
    { MOD|ShiftMask,    XK_3, tag,  {.i = 2} },
    { MOD|ShiftMask,    XK_4, tag,  {.i = 3} },
    { MOD|ShiftMask,    XK_5, tag,  {.i = 4} },
    { MOD|ShiftMask,    XK_6, tag,  {.i = 5} },
    { MOD|ShiftMask,    XK_7, tag,  {.i = 6} },
    { MOD|ShiftMask,    XK_8, tag,  {.i = 7} },
    { MOD|ShiftMask,    XK_9, tag,  {.i = 8} },
};

#endif
