#!/bin/sh
wm=wmaker

if [ "$wm" = fvwm ]; then
    if [ -r /etc/fvwmrc ]; then
        exec /usr/X11/bin/fvwm -f /etc/fvwmrc
    fi
    exec /usr/X11/bin/fvwm
fi
if [ "$wm" = wmaker ]; then
    if [ -x /usr/X11/bin/wmaker ]; then
        exec /usr/X11/bin/wmaker
    fi
    if [ -x /usr/X11/bin/fvwm ]; then
        exec /usr/X11/bin/fvwm -f /etc/fvwmrc
    fi
    if [ -x /usr/X11/bin/xterm ]; then
        exec /usr/X11/bin/xterm
    fi
    exec /usr/X11/bin/xclock
fi
echo 'xinitrc: unknown window manager' >&2
exit 1
