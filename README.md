# lswm

A Minimal X11 tiling/floating window manager written in C, IT IS `NOT` a dwm fork.its independent!

## Dependencies

- `gcc` (or `cc`)
- `make`
- `libX11`
- `libXinerama`

## Install

```sh
git clone https://github.com/EliBytes-larp/lswm.git
cd lswm
make
sudo make clean install
```

## Keybinds

`Mod` = Super/Windows key.

- `Mod+Enter` open terminal
- `Mod+D` open launcher
- `Mod+Shift+Q` close window
- `Mod+Shift+E` quit lswm
- `Mod+Arrow` focus window (direction)
- `Mod+Shift+Arrow` move/swap window
- `Mod+Ctrl+Arrow` resize floating window (or master split)
- `Mod+Alt+Arrow` focus monitor
- `Mod+Alt+Shift+Arrow` send window to monitor
- `Mod+Space` toggle floating/tiling
- `Mod+F` fullscreen
- `Mod+1..9` switch workspace
- `Mod+Shift+1..9` move window to workspace

Mouse: `Mod+Left` drag move, `Mod+Right` drag resize.

## Config

Edit `config.h`, then rebuild with `sudo make clean install`.

## Mirror :

>https://codeberg.org/EliBytes/lswm
