# lswm

A lightweight,simple X11 window manager written in C.

## Build

```sh
make
sudo make clean install
```

Dependencies: `libX11`, `libXinerama`, `libXft`.

Debug build:

```sh
make debug
```

## Run

Add `exec lswm` to `.xinitrc`, or add a desktop session entry.

## Config

Edit `config.h` and rebuild.

Defaults (see `config.h`):
- `Mod+Enter` terminal (`xterm`), `Mod+s` launcher (`cast`), `Mod+l` lock (`xlock`)
- `Mod+Arrows` focus, `Mod+Shift+Arrows` move, `Mod+Ctrl+Arrows` resize
- `Mod+Alt+Left/Right` toggle master side
- `Mod+Space` float, `Mod+f` fullscreen, `Mod+w` tile/monocle, `Mod+b` bar
- `Mod+1..9` view tag, `Mod+Shift+1..9` send window to tag
- `Mod+,/.` focus monitor, `Mod+Shift+,/.` send to monitor
- `Mod+Shift+q` close window, `Mod+r` reload, `Mod+Shift+e` quit
- Mouse: `Mod+Button1` move floating window, `Mod+Button3` resize
