# xbase

xbase uses the real TinyX core imported from the legacy project9 tree
(pgavlin/tinyx db4a12b4d2ca65420432ad59f62200a42a4556e3).
The Xlib 1.1.5, X.Org xinit 1.0.5, Xorgproto 2024.1 and FVWM 2.2.5
imports retain their original source notices and licenses. TinyX is GPLv3.

make native-x11 builds the native static server, Xlib, FVWM, xinit and
an Xlib window test. make xbase-package stages xbase.tgz. make run-xbase
builds a disposable UFS1 image for QEMU. At the bootstrap prompt run
/bin/ksh /usr/X11/bin/startx (or enter ksh and run startx).
The default session uses FVWM. startx and xinitrc are generated from the
original xinit templates, with project9 paths and local-session changes.
Xsession and xsession use the same upstream xinitrc template, not xdm.

make smoke-xbase and make smoke-xbase-ahci test the headless server,
actual Xlib window creation and pixel readback over a local socket.
The graphical session must also be checked manually.

This is a single-user experimental local display :0, without TCP or
Xauthority authentication. Do not expose it to untrusted clients or use
it as a multiuser display server. xterm, xrdb, xmodmap, xauth, MIT-SHM,
full locale support and persistent package installation are not included.
The archive is a staging package, not an in-guest installer.
