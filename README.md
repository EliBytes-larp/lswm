# lswm

A lightweight,simple X11 window manager in C that handles both tiling and floating layouts.

It sticks to the basics you actually need:
- Master and equal-stack tiling
- Floating and fullscreen windows
- Nine workspaces with multi-monitor support
- Focus-follows-mouse and directional controls
- Core EWMH hints for windows, desktops, and panels

## Requirements

You will need a C compiler, `make`, and the development headers for X11, Xinerama, and Xft.

## Setup

Clone the repository from "https://github.com/EliBytes-larp/lswm", enter the folder, and run `sudo make clean install`.

## Customization

All settings—like fonts, bar placement, colors, and status formatting—live inside `config.h`. The status bar hides automatically during fullscreen, or you can toggle it manually.

To update your setup without closing open apps:
1. Edit your settings file and run `sudo make` to compile and install.
2. Press `Mod+R` to reload in place (if your changes have syntax errors, the build stops safely without crashing your session).

## Controls

`Mod` refers to the Super (Windows) key.

- **Apps & Session:** Launch terminal (`Mod+Enter`), open app menu (`Mod+S`), close window (`Mod+Shift+Q`), reload (`Mod+R`), or exit (`Mod+Shift+E`).
- **Window Movement:** Focus or swap windows using `Mod` + arrow keys (add `Shift` to move), or drag with `Mod` + mouse buttons.
- **Layout & Sizing:** Toggle floating (`Mod+Space`), fullscreen (`Mod+F`), or the bar (`Mod+B`), and adjust splits with `Mod+Ctrl` + arrows.
- **Workspaces & Screens:** Switch or send windows across 9 workspaces with `Mod` (+ `Shift`) + `1..9`, or jump monitors with `Mod+Alt` + arrows.

*(Volume and brightness keys are also configurable inside `config.h`.)*

## Mirror

>"https://codeberg.org/EliBytes/lswm".
