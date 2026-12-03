# Window Maker 0.96.0 on Project9

The native port builds upstream Window Maker, WINGs, WRaster, libWMaker,
WPrefs, Fontconfig, Xft, XRender and Expat against Project9's i386 SDK.
The upstream source and build target are retained, but the native port is no
longer included in the release. FVWM is the default and mandatory X11 window
manager. The optional Window Maker package is built under `/usr/local` and
requires an existing X11 installation, preferably the desktop profile.
The current package ABI is provisional; build from the same Project9 revision
as the target image. Do not publish this experimental port to stable.
Existing personal `.xinitrc` and GNUstep defaults are not overwritten.

## developer build and repository installation

Commit the reviewed source changes before building a distributable package.

```sh
make -j4 ARCH=i386 PKSH=legacy windowmaker-package
```

The output is `build/i386/packages/windowmaker-0.96.0-i386.tar.gz`. The
package contains upstream notices and a `SOURCE` file identifying the exact
Project9 source revision and build command. Push that revision and retain
complete corresponding source before distributing the GPL package. Use the
host publication tool described in [packages.md](packages.md) to add it to
the current repository; the build itself does not sign or publish it.

After publication, on Project9:

```sh
pkg_add windowmaker
pkg_check windowmaker
startx /usr/local/bin/wmaker
```

The plain `startx` command still starts FVWM. To remove Window Maker, exit its
session first, then run `pkg_delete windowmaker`. Personal GNUstep settings
are outside the package database and are not removed. Old personal defaults
can still refer to pre-package paths; inspect or migrate them manually.

On first launch, `wmaker.inst --batch` creates the missing user defaults
under `~/GNUstep` without overwriting existing settings. The installer can
also be run manually before starting X. Global defaults are in
`/usr/local/etc/WindowMaker`, with themes, icons and menu resources in
`/usr/local/share/WindowMaker`. Launch `WPrefs` from the desktop menu or an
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
session exit on a disposable installation before using this port daily. Native package startup and rendering must be
qualified separately from host archive validation.
