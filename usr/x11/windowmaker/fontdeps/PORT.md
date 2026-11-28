# Window Maker font libraries

The native build uses Expat 2.11.0, libXrender 0.9.12, libXft 2.3.9 and
Fontconfig 2.15.0. The sources and build rules are integrated in the tree.
Fontconfig provides in-memory font discovery and matching; persistent cache
support is disabled. FreeType provides TrueType rasterization. The linked
Window Maker and WPrefs executables are included in the base release.

```sh
make check-xsession check-windowmaker-expat
make windowmaker-fontdeps-test
```

The Expat host test checks XML parsing and error handling. Run the native
XRender test in a guest X session. See [Window Maker](../../../../Documentation/windowmaker.md)
for desktop usage. Upstream license files remain with the sources.
