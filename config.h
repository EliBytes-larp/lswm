#ifndef CONFIG_H
#define CONFIG_H

#include <X11/XF86keysym.h>
#include <X11/keysym.h>

/* Appearance & Layout */
static const unsigned int borderpx   = 1;     /* Window border px (0 = none) */
static const unsigned int gappih     = 4;     /* Inner gap between windows */
static const unsigned int gappoh     = 8;     /* Outer gap at screen edges */
static const float        mfact      = 0.55f; /* Master area ratio (0.1..0.9) */
static const int          masterleft = 1;     /* 1 = master left, 0 = right */
static const int          hoverfocus = 1;     /* 1 = focus on hover, 0 = click */

/* Colors (#RRGGBB) */
static const char col_norm[]   = "#3a3a3a";   /* Unfocused border */
static const char col_sel[]    = "#5f87af";   /* Focused border & active tag bg */
static const char col_bg[]     = "#1c1c1c";   /* Bar background */
static const char col_fg[]     = "#bcbcbc";   /* Normal bar text */
static const char col_selfg[]  = "#eeeeee";   /* Selected tag & layout icon fg */
static const char col_status[] = "#9e9e9e";   /* Window title & status text */
static const char col_occ[]    = "#6c6c6c";   /* Occupied (unselected) tag indicator */

/* Bar & Tags */
static const char         font[]      = "monospace:size=10";
static const int          bar         = 1;    /* 1 = show built-in bar, 0 = hide */
static const int          bartop      = 1;    /* 1 = top edge, 0 = bottom edge */
static const unsigned int barpad      = 2;    /* Horizontal cell/text padding */
static const unsigned int barborder   = 1;    /* Accent border thickness */

static const char  icon_tile[]  = "[#]";      /* Tiled layout label */
static const char  icon_float[] = "[~]";      /* Floating layout label */
static const char  icon_mono[]  = "[=]";      /* Monocle layout label */
static const char *tagicons[]   = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };

/* Commands (NULL-terminated argv arrays in $PATH) */
static const char *termcmd[]    = { "xterm", NULL };   /* Terminal emulator */
static const char *menucmd[]    = { "cast", NULL };    /* App launcher */
static const char *lockcmd[]    = { "xlock", NULL };   /* Screen Locker */
static const char *volupcmd[]   = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };  /* Volume up 5% */
static const char *voldowncmd[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };  /* Volume down 5% */
static const char *volmutecmd[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };     /* Toggle audio mute */
static const char *micmutecmd[] = { "pactl", "set-source-mute", "@DEFAULT_SOURCE@", "toggle", NULL }; /* Toggle mic mute */
static const char *brupcmd[]    = { "brightnessctl", "set", "5%+", NULL };  /* Brightness up 5% */
static const char *brdowncmd[]  = { "brightnessctl", "set", "5%-", NULL };  /* Brightness down 5% */

/* Keybindings */
/* MOD: Mod4Mask = Super/Win, Mod1Mask = Alt */
/* Directions (.i): 0 = left, 1 = right, 2 = up, 3 = down */
#define MOD Mod4Mask
#define TAGKEYS(KEY,TAG) \
	{ MOD,           KEY, view, { .i = TAG } }, \
	{ MOD|ShiftMask, KEY, tag,  { .i = TAG } }

static const Key keys[] = {
	/* modifier             key                     function          argument */
	/* Terminal, app launcher & WM controls */
	{ MOD,                  XK_Return,              spawncmd,         { .v = termcmd } }, /* Open terminal */
	{ MOD,                  XK_s,                   spawncmd,         { .v = menucmd } }, /* Open app launcher */
	{ MOD,                  XK_l,                   spawncmd,         { .v = lockcmd } }, /* Lock Screen */
	{ MOD|ShiftMask,        XK_q,                   killclient,       { 0 } },            /* Close focused window */
	{ MOD|ShiftMask,        XK_e,                   quitwm,           { 0 } },            /* Exit window manager */
	{ MOD,                  XK_r,                   reloadwm,         { 0 } },            /* Reload configuration */

	/* Focus, move & resize */
	{ MOD,                  XK_Left,                focusdir,         { .i = 0 } },
	{ MOD,                  XK_Right,               focusdir,         { .i = 1 } },
	{ MOD,                  XK_Up,                  focusdir,         { .i = 2 } },
	{ MOD,                  XK_Down,                focusdir,         { .i = 3 } },
	{ MOD|ShiftMask,        XK_Left,                movewindir,       { .i = 0 } },
	{ MOD|ShiftMask,        XK_Right,               movewindir,       { .i = 1 } },
	{ MOD|ShiftMask,        XK_Up,                  movewindir,       { .i = 2 } },
	{ MOD|ShiftMask,        XK_Down,                movewindir,       { .i = 3 } },
	{ MOD|ControlMask,      XK_Left,                resizewin,        { .i = 0 } },
	{ MOD|ControlMask,      XK_Right,               resizewin,        { .i = 1 } },
	{ MOD|ControlMask,      XK_Up,                  resizewin,        { .i = 2 } },
	{ MOD|ControlMask,      XK_Down,                resizewin,        { .i = 3 } },
	{ MOD|Mod1Mask,         XK_Left,                togglemaster,     { 0 } },
	{ MOD|Mod1Mask,         XK_Right,               togglemaster,     { 0 } },

	/* Layout & window state */
	{ MOD,                  XK_space,               togglefloating,   { 0 } },
	{ MOD,                  XK_f,                   togglefullscreen, { 0 } },
	{ MOD,                  XK_b,                   togglebar,        { 0 } },
	{ MOD,                  XK_w,                   togglelayout,     { 0 } },

	/* Multi-monitor */
	{ MOD,                  XK_comma,               focusmon,         { .i = -1 } },
	{ MOD,                  XK_period,              focusmon,         { .i = +1 } },
	{ MOD|ShiftMask,        XK_comma,               tagmon,           { .i = -1 } },
	{ MOD|ShiftMask,        XK_period,              tagmon,           { .i = +1 } },

	/* Hardware media & brightness */
	{ 0,                    XF86XK_AudioRaiseVolume,  spawncmd,       { .v = volupcmd } },
	{ 0,                    XF86XK_AudioLowerVolume,  spawncmd,       { .v = voldowncmd } },
	{ 0,                    XF86XK_AudioMute,         spawncmd,       { .v = volmutecmd } },
	{ 0,                    XF86XK_AudioMicMute,      spawncmd,       { .v = micmutecmd } },
	{ 0,                    XF86XK_MonBrightnessUp,   spawncmd,       { .v = brupcmd } },
	{ 0,                    XF86XK_MonBrightnessDown, spawncmd,       { .v = brdowncmd } },

	/* Workspaces (view = switch tag, Shift+view = move window to tag) */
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
