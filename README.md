# lswm

A small, fast X11 window manager written in C.
It does tiling and floating without a bunch of extra stuff.

## What it has

- Master + stack tiling
- Floating + fullscreen windows
- 9 workspaces
- Multi-monitor support (Xinerama)
- Basic EWMH support (desktop/window hints, panels/struts)
- A simple built-in bar

## What you need

- a C compiler
- `make`
- X11 / Xinerama / Xft dev headers

## Get it

```sh
git clone https://github.com/EliBytes-larp/lswm
cd lswm
sudo make clean install
```

Mirror: https://codeberg.org/EliBytes/lswm

## Config

Edit `config.h` for colors, gaps, font, bar, commands, and keybinds.

After changing stuff:

```sh
sudo make clean install
```

Then press `Mod+R` to reload lswm without closing your apps.
If the build fails, your running session stays up.

## Keys

`Mod` = Super/Windows key.

- `Mod+Enter` open terminal
- `Mod+S` open app launcher (`dmenu_run`)
- `Mod+Shift+Q` close focused window
- `Mod+R` reload config/build
- `Mod+Shift+E` quit lswm
- `Mod+Arrow keys` focus windows
- `Mod+Shift+Arrow keys` move windows
- `Mod+Ctrl+Arrow keys` resize
- `Mod+Space` toggle floating
- `Mod+F` toggle fullscreen
- `Mod+B` toggle bar
- `Mod+1..9` switch workspace
- `Mod+Shift+1..9` move window to workspace
- `Mod+Alt+Arrow keys` focus monitor
- `Mod+Alt+Shift+Arrow keys` send window to monitor

Media/brightness keys are in `config.h` too.
