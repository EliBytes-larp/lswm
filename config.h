#ifndef CONFIG_H
#define CONFIG_H

// This is the config.h file. configure and customize this to your liking by:
// running "sudo make"
// then "mod+r" (or refresh if you changed that keybind)

#include <X11/keysym.h>        // key symbols
#include <X11/XF86keysym.h>    // media keysyms

// layout
static const unsigned int borderpx = 1;     // window border width
static const unsigned int gappih   = 4;     // gap between windows
static const unsigned int gappoh   = 8;     // gap at screen edges
static const float mfact           = 0.55f; // master column width fraction

// colors
static const char col_bg[]     = "#2e3440"; // bar background
static const char col_fg[]     = "#d8dee9"; // bar text, inactive tags
static const char col_norm[]   = "#3b4252"; // inactive window border
static const char col_sel[]    = "#88c0d0"; // active border, active tag, bar line
static const char col_selfg[]  = "#2e3440"; // active tag/mode text
static const char col_title[]  = "#d8dee9"; // focused window title
static const char col_status[] = "#d8dee9"; // right-side status text
static const char col_occ[]    = "#88c0d0"; // occupied-workspace marker

// bar
static const char font[]              = "monospace:size=10"; // empty = monospace
static const int bartop               = 1;                   // 1 = top, 0 = bottom
static const unsigned int barpad      = 2;                   // bar text padding
static const unsigned int barborder   = 1;                   // bar edge line width
static const char icon_tile[]         = "[=]";               // mode icon: tiled
static const char icon_float[]        = "[~]";               // mode icon: floating
static const char *tagicons[]         = { "1", "2", "3", "4", "5", "6", "7", "8", "9" }; // workspace labels

// programs
static const char *termcmd[] = { "xterm", NULL };                                                   // Mod+Enter
static const char *menucmd[] = { "dmenu_run", NULL };                                               // Mod+S launcher
static const char *volup[]   = { "sh", "-c", "wpctl set-sink-volume @DEFAULT_SINK@ +5%", NULL };    // volume up
static const char *voldown[] = { "sh", "-c", "wpctl set-sink-volume @DEFAULT_SINK@ -5%", NULL };    // volume down
static const char *volmute[] = { "sh", "-c", "wpctl set-sink-mute @DEFAULT_SINK@ toggle", NULL };   // mute toggle
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };                       // brightness up
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };                       // brightness down

// keys
#define MOD Mod4Mask // modifier key (Super)
static const Key keys[] = {
    // spawn and quit
    { MOD,              XK_Return, spawncmd,         {.v = termcmd} },
    { MOD,              XK_s,      spawncmd,         {.v = menucmd} },
    { MOD|ShiftMask,    XK_q,      killclient,       {0} },
    { MOD|ShiftMask,    XK_e,      quitwm,           {0} },
    { MOD,              XK_r,      reloadwm,         {0} },

    // focus: directional + Tab cycle
    { MOD,              XK_Left,   focusdir,         {.i = 0} },
    { MOD,              XK_Right,  focusdir,         {.i = 1} },
    { MOD,              XK_Up,     focusdir,         {.i = 2} },
    { MOD,              XK_Down,   focusdir,         {.i = 3} },
    { MOD,              XK_Tab,    focusnext,        {.i = 1} },
    { MOD|ShiftMask,    XK_Tab,    focusnext,        {.i = -1} },

    // move/swap window in a direction
    { MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
    { MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
    { MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
    { MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

    // resize window/boundary (exact direction)
    { MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
    { MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
    { MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
    { MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

    // fullscreen, bar, floating
    { MOD,              XK_f,      togglefullscreen, {0} },
    { MOD,              XK_b,      togglebar,        {0} },
    { MOD,              XK_space,  togglefloating,   {0} },

    // monitors: focus / send window
    { MOD|Mod1Mask,           XK_Left,  focusmon, {.i = -1} },
    { MOD|Mod1Mask,           XK_Right, focusmon, {.i = 1} },
    { MOD|Mod1Mask|ShiftMask, XK_Left,  tagmon,   {.i = -1} },
    { MOD|Mod1Mask|ShiftMask, XK_Right, tagmon,   {.i = 1} },

    // media keys
    { 0, XF86XK_AudioRaiseVolume,   spawncmd, {.v = volup} },
    { 0, XF86XK_AudioLowerVolume,   spawncmd, {.v = voldown} },
    { 0, XF86XK_AudioMute,          spawncmd, {.v = volmute} },
    { 0, XF86XK_MonBrightnessUp,    spawncmd, {.v = brup} },
    { 0, XF86XK_MonBrightnessDown,  spawncmd, {.v = brdown} },

    // switch workspace
    { MOD, XK_1, view, {.i = 0} }, { MOD, XK_2, view, {.i = 1} },
    { MOD, XK_3, view, {.i = 2} }, { MOD, XK_4, view, {.i = 3} },
    { MOD, XK_5, view, {.i = 4} }, { MOD, XK_6, view, {.i = 5} },
    { MOD, XK_7, view, {.i = 6} }, { MOD, XK_8, view, {.i = 7} },
    { MOD, XK_9, view, {.i = 8} },

    // move window to workspace
    { MOD|ShiftMask, XK_1, tag, {.i = 0} }, { MOD|ShiftMask, XK_2, tag, {.i = 1} },
    { MOD|ShiftMask, XK_3, tag, {.i = 2} }, { MOD|ShiftMask, XK_4, tag, {.i = 3} },
    { MOD|ShiftMask, XK_5, tag, {.i = 4} }, { MOD|ShiftMask, XK_6, tag, {.i = 5} },
    { MOD|ShiftMask, XK_7, tag, {.i = 6} }, { MOD|ShiftMask, XK_8, tag, {.i = 7} },
    { MOD|ShiftMask, XK_9, tag, {.i = 8} },
};

#endif
