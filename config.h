#ifndef CONFIG_H
#define CONFIG_H

#include <X11/keysym.h>
#include <X11/XF86keysym.h>

// Appearance
static const unsigned int borderpx = 2;   // window border width
static const unsigned int gappih   = 4;   // inner horizontal gap
static const unsigned int gappoh   = 8;   // outer gap
static const float mfact           = 0.55f; // master area size

// Gruvbox colors
static const char col_bg[]     = "#282828"; // bar background
static const char col_fg[]     = "#ebdbb2"; // bar text
static const char col_norm[]   = "#504945"; // normal border
static const char col_sel[]    = "#fe8019"; // selected border / accent
static const char col_selfg[]  = "#282828"; // selected tag text
static const char col_title[]  = "#b8bb26"; // focused window title
static const char col_status[] = "#83a598"; // status text
static const char col_occ[]    = "#fabd2f"; // occupied tag indicator

// Bar
static const char font[]              = "monospace:size=10";
static const int bartop               = 1;   // 1=top, 0=bottom
static const int barcompositing       = 0;   // 1=composited bar
static const unsigned int barpad      = 3;   // bar text padding
static const unsigned int barborder   = 2;   // bar bottom/top line
static const char icon_tile[]         = "[]="; // tiled layout icon
static const char icon_float[]        = "><>"; // floating layout icon
static const char *tagicons[]         = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };

// Commands
static const char *termcmd[] = { "xterm", NULL };
static const char *btcmd[]   = { "blueman-manager", NULL };
static const char *menucmd[] = { "dmenu_run", NULL };
static const char *volup[]   = { "sh", "-c", "wpctl set-sink-volume @DEFAULT_SINK@ +5%", NULL };
static const char *voldown[] = { "sh", "-c", "wpctl set-sink-volume @DEFAULT_SINK@ -5%", NULL };
static const char *volmute[] = { "sh", "-c", "wpctl set-sink-mute @DEFAULT_SINK@ toggle", NULL };
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };

// Keybindings
#define MOD Mod4Mask
static const Key keys[] = {
    // Launch
    { MOD,              XK_Return, spawncmd,         {.v = termcmd} },
    { MOD,              XK_s,      spawncmd,         {.v = menucmd} },
    { MOD|ShiftMask,    XK_b,      spawncmd,         {.v = btcmd} },

    // Window/session
    { MOD|ShiftMask,    XK_q,      killclient,       {0} },
    { MOD|ShiftMask,    XK_e,      quitwm,           {0} },
    { MOD,              XK_r,      reloadwm,         {0} },

    // Focus
    { MOD,              XK_Left,   focusdir,         {.i = 0} },
    { MOD,              XK_Right,  focusdir,         {.i = 1} },
    { MOD,              XK_Up,     focusdir,         {.i = 2} },
    { MOD,              XK_Down,   focusdir,         {.i = 3} },
    { MOD,              XK_Tab,    focusnext,        {.i = 1} },
    { MOD|ShiftMask,    XK_Tab,    focusnext,        {.i = -1} },

    // Move
    { MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
    { MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
    { MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
    { MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

    // Resize
    { MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
    { MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
    { MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
    { MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

    // Layout
    { MOD,              XK_f,      togglefullscreen, {0} },
    { MOD,              XK_b,      togglebar,        {0} },
    { MOD,              XK_space,  togglefloating,   {0} },

    // Monitors
    { MOD|Mod1Mask,           XK_Left,  focusmon, {.i = -1} },
    { MOD|Mod1Mask,           XK_Right, focusmon, {.i = 1} },
    { MOD|Mod1Mask|ShiftMask, XK_Left,  tagmon,   {.i = -1} },
    { MOD|Mod1Mask|ShiftMask, XK_Right, tagmon,   {.i = 1} },

    // Media keys
    { 0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volup} },
    { 0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldown} },
    { 0, XF86XK_AudioMute,         spawncmd, {.v = volmute} },
    { 0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brup} },
    { 0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdown} },

    // Tags (view)
    { MOD, XK_1, view, {.i = 0} }, { MOD, XK_2, view, {.i = 1} },
    { MOD, XK_3, view, {.i = 2} }, { MOD, XK_4, view, {.i = 3} },
    { MOD, XK_5, view, {.i = 4} }, { MOD, XK_6, view, {.i = 5} },
    { MOD, XK_7, view, {.i = 6} }, { MOD, XK_8, view, {.i = 7} },
    { MOD, XK_9, view, {.i = 8} },

    // Tags (move window)
    { MOD|ShiftMask, XK_1, tag, {.i = 0} }, { MOD|ShiftMask, XK_2, tag, {.i = 1} },
    { MOD|ShiftMask, XK_3, tag, {.i = 2} }, { MOD|ShiftMask, XK_4, tag, {.i = 3} },
    { MOD|ShiftMask, XK_5, tag, {.i = 4} }, { MOD|ShiftMask, XK_6, tag, {.i = 5} },
    { MOD|ShiftMask, XK_7, tag, {.i = 6} }, { MOD|ShiftMask, XK_8, tag, {.i = 7} },
    { MOD|ShiftMask, XK_9, tag, {.i = 8} },
};

#endif
