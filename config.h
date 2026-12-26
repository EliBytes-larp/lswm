#ifndef CONFIG_H
#define CONFIG_H

#include <X11/XF86keysym.h>
#include <X11/keysym.h>

// Layout settings
static const unsigned int borderpx = 1;  // window border thickness in pixels
static const unsigned int gappih   = 4;  // inner gap between tiled windows
static const unsigned int gappoh   = 6;  // outer gap between windows and screen edges
static const float       mfact    = 0.55f; // master area size (0.1 to 0.9)

// Colors (hex "#RRGGBB")
static const char col_norm[]   = "#504945"; // unfocused window border
static const char col_sel[]    = "#fe8019"; // focused window border / selected tag accent

static const char col_bg[]     = "#282828"; // bar background
static const char col_fg[]     = "#ebdbb2"; // normal bar text / inactive tags
static const char col_selfg[]  = "#282828"; // text color on the selected tag
static const char col_status[] = "#83a598"; // status text color (right side / title tint)
static const char col_occ[]    = "#fabd2f"; // marker color for occupied tags

// Bar settings
static const char font[]            = "monospace:size=10"; // Xft font name (must be installed)
static const int  bar               = 1; // 1 = show built-in bar, 0 = disable it (for external bars)
static const int  bartop            = 1; // 1 = bar on top, 0 = bar on bottom
static const unsigned int barpad    = 2; // horizontal/vertical text padding inside the bar
static const unsigned int barborder = 1; // thin accent line on the bar edge

// Layout/mode icons shown in the bar
static const char icon_tile[]   = "[#]"; // tiled layout icon
static const char icon_float[]  = "[~]"; // floating mode icon (shown when focused window is floating)
static const char icon_mono[]   = "[M]"; // monocle layout icon
static const char *tagicons[]   = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };
static const int hoverfocus = 1; // 0 = click to focus only, 1 = focus window under mouse (hover)

// Commands (change these to your preferred apps)
static const char *termcmd[] = { "xterm", NULL };    // terminal
static const char *filecmd[] = { "pcmanfm", NULL };  // file manager
static const char *menucmd[] = { "dmenu_run", NULL }; // app launcher

// Media / system commands
static const char *volup[]   = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };
static const char *voldown[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };
static const char *volmute[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };
static const char *brup[]    = { "sh", "-c", "brightnessctl set +5%", NULL };
static const char *brdown[]  = { "sh", "-c", "brightnessctl set 5%-", NULL };

// Keybinds & Modifiers: MOD (Mod4Mask) = Super/Win | ShiftMask = Shift | ControlMask = Ctrl | Mod1Mask = Alt | 0 = None
#define MOD Mod4Mask
static const Key keys[] = {
	// launch
	{ MOD,              XK_Return, spawncmd,         { .v = termcmd } },
	{ MOD,              XK_s,      spawncmd,         { .v = menucmd } },
	{ MOD | ShiftMask,  XK_b,      spawncmd,         { .v = filecmd } },

	// close / quit / reload
	{ MOD | ShiftMask,  XK_q,      killclient,       { 0 } },
	{ MOD | ShiftMask,  XK_e,      quitwm,           { 0 } },
	{ MOD,              XK_r,      reloadwm,         { 0 } },

	// focus (arrows = direction, tab cycles)
	{ MOD,              XK_Left,   focusdir,         { .i = 0 } },
	{ MOD,              XK_Right,  focusdir,         { .i = 1 } },
	{ MOD,              XK_Up,     focusdir,         { .i = 2 } },
	{ MOD,              XK_Down,   focusdir,         { .i = 3 } },
	{ MOD,              XK_Tab,    focusnext,        { .i = 1 } },
	{ MOD | ShiftMask,  XK_Tab,    focusnext,        { .i = -1 } },

	// move focused window
	{ MOD | ShiftMask,  XK_Left,   movewindir,       { .i = 0 } },
	{ MOD | ShiftMask,  XK_Right,  movewindir,       { .i = 1 } },
	{ MOD | ShiftMask,  XK_Up,     movewindir,       { .i = 2 } },
	{ MOD | ShiftMask,  XK_Down,   movewindir,       { .i = 3 } },

	// resize focused window
	{ MOD | ControlMask, XK_Left,  resizewin,        { .i = 0 } },
	{ MOD | ControlMask, XK_Right, resizewin,        { .i = 1 } },
	{ MOD | ControlMask, XK_Up,    resizewin,        { .i = 2 } },
	{ MOD | ControlMask, XK_Down,  resizewin,        { .i = 3 } },

	// toggles
	{ MOD,              XK_f,      togglefullscreen, { 0 } },
	{ MOD,              XK_b,      togglebar,        { 0 } },
	{ MOD,              XK_space,  togglefloating,   { 0 } },
	{ MOD,              XK_m,      togglelayout,     { 0 } },

	// monitors
	{ MOD | Mod1Mask,           XK_Left,  focusmon, { .i = -1 } },
	{ MOD | Mod1Mask,           XK_Right, focusmon, { .i = 1 } },
	{ MOD | Mod1Mask | ShiftMask, XK_Left,  tagmon,   { .i = -1 } },
	{ MOD | Mod1Mask | ShiftMask, XK_Right, tagmon,   { .i = 1 } },

	// media keys
	{ 0, XF86XK_AudioRaiseVolume,  spawncmd, { .v = volup } },
	{ 0, XF86XK_AudioLowerVolume,  spawncmd, { .v = voldown } },
	{ 0, XF86XK_AudioMute,         spawncmd, { .v = volmute } },
	{ 0, XF86XK_MonBrightnessUp,   spawncmd, { .v = brup } },
	{ 0, XF86XK_MonBrightnessDown, spawncmd, { .v = brdown } },

	// workspaces
	{ MOD, XK_1, view, { .i = 0 } }, { MOD, XK_2, view, { .i = 1 } },
	{ MOD, XK_3, view, { .i = 2 } }, { MOD, XK_4, view, { .i = 3 } },
	{ MOD, XK_5, view, { .i = 4 } }, { MOD, XK_6, view, { .i = 5 } },
	{ MOD, XK_7, view, { .i = 6 } }, { MOD, XK_8, view, { .i = 7 } },
	{ MOD, XK_9, view, { .i = 8 } },

	// send window to workspace
	{ MOD | ShiftMask, XK_1, tag, { .i = 0 } }, { MOD | ShiftMask, XK_2, tag, { .i = 1 } },
	{ MOD | ShiftMask, XK_3, tag, { .i = 2 } }, { MOD | ShiftMask, XK_4, tag, { .i = 3 } },
	{ MOD | ShiftMask, XK_5, tag, { .i = 4 } }, { MOD | ShiftMask, XK_6, tag, { .i = 5 } },
	{ MOD | ShiftMask, XK_7, tag, { .i = 6 } }, { MOD | ShiftMask, XK_8, tag, { .i = 7 } },
	{ MOD | ShiftMask, XK_9, tag, { .i = 8 } },
};

#endif
