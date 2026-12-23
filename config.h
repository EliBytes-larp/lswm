#ifndef CONFIG_H
#define CONFIG_H

#include <X11/keysym.h>
#include <X11/XF86keysym.h>

// Window border thickness in pixels.
static const unsigned int borderpx = 1;
// Space between tiled windows (inner gap).
static const unsigned int gappih   = 4;
// Space between windows and the screen edge (outer gap).
static const unsigned int gappoh   = 6;
// Master window size as a fraction of the screen (0.55 = 55%).
static const float mfact           = 0.55f;

// Colors use hex format: "#RRGGBB".
static const char col_bg[]     = "#282828"; // Bar background.
static const char col_fg[]     = "#ebdbb2"; // Normal bar text.
static const char col_norm[]   = "#504945"; // Border color for unfocused windows.
static const char col_sel[]    = "#fe8019"; // Border for focused window + selected tag background.
static const char col_selfg[]  = "#282828"; // Text color for the selected tag.
static const char col_title[]  = "#b8bb26"; // Focused window title text in the bar.
static const char col_status[] = "#83a598"; // Status text on the right side of the bar.
static const char col_occ[]    = "#fabd2f"; // Text color for tags that have windows.

// Bar settings.
static const char font[]            = "monospace:size=10"; // Bar font.
static const int bartop             = 1;                    // 1 = bar on top, 0 = bar on bottom.
static const unsigned int barpad    = 2;                    // Space inside the bar.
static const unsigned int barborder = 1;                    // Bar border thickness.
static const char icon_tile[]       = "[#]";                // Icon shown in tiling layout.
static const char icon_float[]      = "[~]";                // Icon shown in floating layout.
static const char icon_mono[]       = "[M]";                // Icon shown in monocle layout.
static const char *tagicons[]       = { "1", "2", "3", "4", "5", "6", "7", "8", "9" }; // Workspace names.

// Commands run by keybinds. Each list ends with NULL.
static const char *termcmd[] = { "xterm", NULL };       // Terminal.
static const char *filecmd[] = { "pcmanfm", NULL };     // File manager.
static const char *menucmd[] = { "dmenu_run", NULL };   // App launcher.
static const char *volup[]   = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };
static const char *voldown[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };
static const char *volmute[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };

// Keybinds.
// MOD is the main modifier key (Mod4Mask = Super/Windows key).
// Format: { modifiers, key, action, argument }
// Argument: {.v = command} runs a command, {.i = number} passes a number, {0} means none.
#define MOD Mod4Mask
static const Key keys[] = {
	// App shortcuts.
	{ MOD,              XK_Return, spawncmd,         {.v = termcmd} },
	{ MOD,              XK_s,      spawncmd,         {.v = menucmd} },
	{ MOD|ShiftMask,    XK_b,      spawncmd,         {.v = filecmd} },

	// Window/session actions.
	{ MOD|ShiftMask,    XK_q,      killclient,       {0} }, // Close focused window.
	{ MOD|ShiftMask,    XK_e,      quitwm,           {0} }, // Quit lswm.
	{ MOD,              XK_r,      reloadwm,         {0} }, // Reload lswm.

	// Focus windows (0=left, 1=right, 2=up, 3=down).
	{ MOD,              XK_Left,   focusdir,         {.i = 0} },
	{ MOD,              XK_Right,  focusdir,         {.i = 1} },
	{ MOD,              XK_Up,     focusdir,         {.i = 2} },
	{ MOD,              XK_Down,   focusdir,         {.i = 3} },
	{ MOD,              XK_Tab,    focusnext,        {.i = 1} },  // Next window.
	{ MOD|ShiftMask,    XK_Tab,    focusnext,        {.i = -1} }, // Previous window.

	// Move focused window (0=left, 1=right, 2=up, 3=down).
	{ MOD|ShiftMask,    XK_Left,   movewindir,       {.i = 0} },
	{ MOD|ShiftMask,    XK_Right,  movewindir,       {.i = 1} },
	{ MOD|ShiftMask,    XK_Up,     movewindir,       {.i = 2} },
	{ MOD|ShiftMask,    XK_Down,   movewindir,       {.i = 3} },

	// Resize focused window (0=left, 1=right, 2=up, 3=down).
	{ MOD|ControlMask,  XK_Left,   resizewin,        {.i = 0} },
	{ MOD|ControlMask,  XK_Right,  resizewin,        {.i = 1} },
	{ MOD|ControlMask,  XK_Up,     resizewin,        {.i = 2} },
	{ MOD|ControlMask,  XK_Down,   resizewin,        {.i = 3} },

	// Layout/window toggles.
	{ MOD,              XK_f,      togglefullscreen, {0} },
	{ MOD,              XK_b,      togglebar,        {0} },
	{ MOD,              XK_space,  togglefloating,   {0} },
	{ MOD,              XK_m,      togglelayout,     {0} }, // Cycle tile/monocle/float.

	// Monitor controls (-1 = previous monitor, 1 = next monitor).
	{ MOD|Mod1Mask,           XK_Left,  focusmon, {.i = -1} },
	{ MOD|Mod1Mask,           XK_Right, focusmon, {.i = 1} },
	{ MOD|Mod1Mask|ShiftMask, XK_Left,  tagmon,   {.i = -1} },
	{ MOD|Mod1Mask|ShiftMask, XK_Right, tagmon,   {.i = 1} },

	// Media/brightness keys.
	{ 0, XF86XK_AudioRaiseVolume,  spawncmd, {.v = volup} },
	{ 0, XF86XK_AudioLowerVolume,  spawncmd, {.v = voldown} },
	{ 0, XF86XK_AudioMute,         spawncmd, {.v = volmute} },
	{ 0, XF86XK_MonBrightnessUp,   spawncmd, {.v = brup} },
	{ 0, XF86XK_MonBrightnessDown, spawncmd, {.v = brdown} },

	// Switch to workspace 1-9.
	{ MOD, XK_1, view, {.i = 0} }, { MOD, XK_2, view, {.i = 1} },
	{ MOD, XK_3, view, {.i = 2} }, { MOD, XK_4, view, {.i = 3} },
	{ MOD, XK_5, view, {.i = 4} }, { MOD, XK_6, view, {.i = 5} },
	{ MOD, XK_7, view, {.i = 6} }, { MOD, XK_8, view, {.i = 7} },
	{ MOD, XK_9, view, {.i = 8} },

	// Move focused window to workspace 1-9.
	{ MOD|ShiftMask, XK_1, tag, {.i = 0} }, { MOD|ShiftMask, XK_2, tag, {.i = 1} },
	{ MOD|ShiftMask, XK_3, tag, {.i = 2} }, { MOD|ShiftMask, XK_4, tag, {.i = 3} },
	{ MOD|ShiftMask, XK_5, tag, {.i = 4} }, { MOD|ShiftMask, XK_6, tag, {.i = 5} },
	{ MOD|ShiftMask, XK_7, tag, {.i = 6} }, { MOD|ShiftMask, XK_8, tag, {.i = 7} },
	{ MOD|ShiftMask, XK_9, tag, {.i = 8} },
};

#endif
