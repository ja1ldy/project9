# Window Maker 0.96.0 on Project9

The native port builds upstream Window Maker, WINGs, WRaster, libWMaker,
WPrefs, Fontconfig, Xft, XRender and Expat against Project9's i386 SDK.
The desktop and its resources are included in the normal base release.
Upstream licensing notices are installed in `/usr/share/doc/windowmaker`.

## Build and start

```sh
make windowmaker
make -j4
make release
```

In Project9, select `wm=wmaker` in `~/.xinitrc`, or replace the file with:

```sh
#!/bin/sh
exec /usr/X11/bin/wmaker
```

Run `chmod +x ~/.xinitrc` and `startx`. To return to FVWM, use `wm=fvwm`
with the system xinitrc or `exec /usr/X11/bin/fvwm -f /etc/fvwmrc`.
Window Maker is the default for fresh installations. Existing personal
`.xinitrc` files are not overwritten.

On first launch, `wmaker.inst --batch` creates the missing user defaults
under `~/GNUstep` without overwriting existing settings. The installer can
also be run manually before starting X. Global defaults are in
`/etc/WindowMaker`, with themes, icons and menu resources in
`/usr/X11/share/WindowMaker`. Launch `WPrefs` from the desktop menu or an
xterm. Default animations are disabled to reduce software rendering load. The
Print shortcut is disabled until a matching keyboard binding is available.

## Font support and limits

Fontconfig uses real font discovery and matching with in-memory caches.
Persistent Fontconfig caches are disabled pending filesystem API support.
The existing DejaVu Sans Mono font is used for the default families. Xft
and FreeType provide scalable antialiased text through XRender. PNG,
JPEG and internal XPM decoding are available. Optional TIFF, Pango,
Xinerama, XIM and shared memory features are not enabled. Some upstream
optional command line tools and signal-driven reload operations are not
included. Window Maker is GPL licensed; the component licenses are retained.

## Tests

`python3 tools/windowmaker-font-test.py` exercises WPrefs font enumeration
with zero, one and several discovered fonts, duplicate families, and failed
Fontconfig queries. It checks space for both generic font families.

`make check-xsession check-windowmaker-expat` runs host-side tests.
`make windowmaker-wraster-test windowmaker-wmlib-test windowmaker-fontdeps-test`
builds native guest test programs. Run the latter in Project9, with an
active X server where required. Check desktop startup, opening xterm,
window movement, workspaces, the dock, WPrefs, settings persistence and
session exit on a disposable installation before using this port daily.
