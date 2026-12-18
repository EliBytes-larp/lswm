# lswm

A tiny X11 tiling/floating window manager in C. Not a dwm fork.

Just the essentials: master/stack tiling (equal stack), floating,
fullscreen, 9 workspaces, multi-monitor (Xinerama), focus-follows-mouse,
directional focus/move/resize, minimal `_NET_` hints (fullscreen, active
window, client list, current desktop, `_NET_WM_STRUT` work area).
`_NET_WM_STRUT_PARTIAL` is not supported.

## Dependencies

- `cc` / `gcc`
- `make`
- `libX11`
- `libXinerama`
- `libXft`

## Install

```sh
git clone https://github.com/EliBytes-larp/lswm.git
cd lswm
make
sudo make clean install
```

## Reloading the config (no logout)

Edit `config.h`, rebuild, then press **`Mod+R`**. lswm tears itself down
cleanly and `exec`s the new binary in its place (same process, windows
stay open), then re-scans and re-tiles everything. So:

```sh
$EDITOR config.h
sudo make
# press Mod+R
```

`sudo make` compiles *and* installs the fresh binary, so `Mod+R` in
the already-running session execs exactly that binary.

The recompile is deliberate — a two-step safety check: if `config.h`
breaks the build, `make` fails and the currently running lswm is
completely untouched. Fix the config, rebuild, then `Mod+R`, which
only ever execs a successfully built binary, in place, same process.

Note: on reload, every window keeps its workspace, monitor, floating
state, and position (persisted in an `_LSWM_STATE` property on each
window), and the layout is rebuilt around them.

## Keybinds

`Mod` = Super/Windows key.

- `Mod+Enter` open terminal
- `Mod+S` open launcher
- `Mod+R` reload config (re-exec after rebuilding)
- `Mod+Shift+Q` close window
- `Mod+Shift+E` quit lswm
- `Mod+Arrow` focus window (direction)
- `Mod+Shift+Arrow` move/swap window
- `Mod+Ctrl+Left/Right` resize master split (`Mod+Ctrl+Up/Down` resize floating height)
- `Mod+Alt+Arrow` focus monitor
- `Mod+Alt+Shift+Arrow` send window to monitor
- `Mod+Space` toggle floating/tiling
- `Mod+F` fullscreen
- `Mod+B` toggle bar
- `Mod+1..9` switch workspace
- `Mod+Shift+1..9` move window to workspace
- Media keys: volume / brightness (see `config.h`)

Mouse: `Mod+Left` drag move, `Mod+Right` drag resize.

## Config

Edit `config.h`, run `sudo make` (compiles + installs), then press
`Mod+R`. Plain `make` only compiles `./lswm` without installing.

Bar: set `font` (fontconfig name, e.g. `"monospace:size=10"`; falls back to the system monospace, then `fixed`), `tagicons[]`, `icon_tile`/`icon_float`, `statusfmt`
(strftime time codes; `%ram` = RAM used %), `bartop` (1 = top,
0 = bottom), and `barborder` (border line thickness in px)
in `config.h`. Colors are just `col_bg`, `col_fg`,
`col_norm`, `col_sel` — bar, borders, active tag, mode box, and the
occupied-workspace indicators above the tags all draw from them.
The bar hides while a fullscreen window is shown on its monitor;
`Mod+B` toggles it manually.

## Mirror :

>https://codeberg.org/EliBytes/lswm
