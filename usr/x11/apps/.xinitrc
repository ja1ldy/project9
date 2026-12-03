#!/bin/sh
if [ -r /etc/fvwmrc ]; then
    exec /usr/X11/bin/fvwm -f /etc/fvwmrc
fi
exec /usr/X11/bin/fvwm
