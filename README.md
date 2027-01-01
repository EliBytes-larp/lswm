# lswm

A lightweight, simple X11 window manager written in C.

## Features

- Tiling (master/stack) and monocle layouts
- Floating windows, fullscreen, and mouse move/resize
- 9 tags
- Built-in status bar (tags, layout, title, root status text)
- Gaps, configurable colors/font/keys
- Optional hover focus
- Reloads in place (`Mod+r`)

## Dependencies

- `libX11`
- `libXft`
- `fontconfig`
- C compiler (`cc`/`gcc`/`clang`)
- `make`
- X11 headers

## Build

```sh
git clone https://github.com/EliBytes-larp/lswm
cd lswm
make
sudo make clean install
```

## Run

Add `exec lswm` to `~/.xinitrc`:

```sh
exec lswm
```

Or run it from an X session/startup script as your window manager.

## Configuration

Settings live in `config.h` (appearance, commands, bar, keybinds, etc.). After editing:

```sh
sudo make clean install
```

## Default keys

`Mod` is Super.

- `Mod+Enter` — terminal
- `Mod+s` — launcher
- `Mod+l` — lock
- `Mod+Shift+q` — close window
- `Mod+Shift+e` — quit
- `Mod+r` — reload
- `Mod+Arrow keys` — focus
- `Mod+Shift+Arrow keys` — move window
- `Mod+Ctrl+Arrow keys` — resize
- `Mod+Alt+Left/Right` — move master side
- `Mod+Space` — toggle floating
- `Mod+f` — toggle fullscreen
- `Mod+b` — toggle bar
- `Mod+w` — toggle layout
- `Mod+1..9` — view tag
- `Mod+Shift+1..9` — move window to tag
- `Mod+Button1` / `Mod+Button3` — move/resize floating window

## Notes

- Root window name is used as the bar status text.
- Default commands in `config.h` use `xterm`, `cast`, `xlock`, `pactl`, and `brightnessctl`; change them to match your workflow.
