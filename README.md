# lswm

Minimal X11 floating/tiling window manager written in C.

## How to Get it

```sh
git clone https://github.com/EliBytes-larp/lswm
cd lswm
make
sudo make clean install
```

Dependencies: X11 dev headers/libs (`libX11`, `libXinerama`, `libXft`).

## Run

- From a display manager: select **lswm** (if you add a session file).
- From `~/.xinitrc`: `exec lswm`

## Config

Edit `config.h`, then rebuild (`make clean && make`).

Defaults:
- `MOD+Enter` terminal (`xterm`)
- `MOD+p` launcher (`dmenu_run`)
- `MOD+j/k` or `MOD+Arrows` focus, `MOD+Shift+Arrows` move, `MOD+Ctrl+Arrows` resize
- `MOD+Space` toggle floating, `MOD+f` fullscreen
- `MOD+q` close window, `MOD+Shift+q` quit, `MOD+Shift+r` reload
- `MOD+b` toggle bar, `MOD+m` tile/monocle layout
- `MOD+1..9` view workspace, `MOD+Shift+1..9` send window
- `MOD+,/.` focus monitor, `MOD+Shift+,/.` send to monitor
- Mouse: `MOD+Button1` move, `MOD+Button3` resize
