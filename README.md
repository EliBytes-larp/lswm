# lswm
A lightweight,simple (X11 based) window manager written in C.

## What it has

- Master + stack tiling
- Monocle layout
- Floating + fullscreen windows
- 9 workspaces
- Multi-monitor support (Xinerama)
- ICCCM/EWMH support (WM_DELETE_WINDOW, WM_TAKE_FOCUS, desktop/window hints, panels/struts)
- Opaque borders that stay visible under compositors with 32-bit ARGB clients
- UNIX-socket IPC for runtime control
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

Old Mirror: https://codeberg.org/EliBytes/lswm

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
- `Mod+M` toggle monocle layout
- `Mod+F` toggle fullscreen
- `Mod+B` toggle bar
- `Mod+1..9` switch workspace
- `Mod+Shift+1..9` move window to workspace
- `Mod+Alt+Arrow keys` focus monitor
- `Mod+Alt+Shift+Arrow keys` send window to monitor

You can also click the layout icon in the bar to toggle floating.
Media/brightness keys are in `config.h` too.

## Runtime control (IPC)

lswm listens on `/tmp/lswm.sock`. The bundled `ipc_client` sends
newline-delimited plain-text commands and prints the reply:

```sh
ipc_client focus next
ipc_client focus prev
ipc_client workspace 3
ipc_client fullscreen
ipc_client close
ipc_client border_width 2
ipc_client border_color '#fe8019' '#504945'
ipc_client restart
ipc_client quit
```

Replies start with `ok:` or `error:`. lswm listens on `/tmp/lswm.sock` by
default; set `LSWM_SOCKET` to use a different path for both the WM and the
client, or pass `-s /path/to.sock` to the client only. The socket is removed on
exit and stale sockets are cleaned up on startup.
