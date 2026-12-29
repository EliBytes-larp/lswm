# lswm

Minimal X11 tiling/floating window manager in C.

## Build

```sh
git clone https://github.com/EliBytes-larp/lswm
cd lswm
make
sudo make clean install
```

Dependencies: `libX11`, `libXinerama`, `libXft` headers/libs.

## Run

- `.xinitrc`: `exec lswm`
- Or add a desktop session entry for your display manager.

## Config

Edit `config.h`, then rebuild:

```sh
make clean && make
```

Defaults (see `config.h`):
- `Mod+Enter` terminal (`st`), `Mod+s` launcher (`dmenu_run`), `Mod+l` lock (`slock`)
- `Mod+Arrows` focus, `Mod+Shift+Arrows` move, `Mod+Ctrl+Arrows` resize
- `Mod+Alt+Left/Right` toggle master side (`masterleft` default in config)
- `Mod+Space` float, `Mod+f` fullscreen, `Mod+w` tile/monocle, `Mod+b` bar
- `Mod+1..9` view tag, `Mod+Shift+1..9` send window to tag
- `Mod+,/.` focus monitor, `Mod+Shift+,/.` send to monitor
- `Mod+Shift+q` close window, `Mod+r` reload, `Mod+Shift+e` quit
- Mouse: `Mod+Button1` move floating window, `Mod+Button3` resize
