#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
"""Render the imported X.Org xinit templates for the single-user port."""
import pathlib, re, subprocess, sys
cc, source, output = sys.argv[1:]
macros = dict(SHELL_CMD='/bin/ksh',XINITDIR='/etc/X11/xinit',BINDIR='/usr/X11/bin',XTERM='/usr/X11/bin/xterm',XSERVER='/usr/X11/bin/xbase',XINIT='/usr/X11/bin/xinit',FVWM='/usr/X11/bin/fvwm',XRDB='/usr/X11/bin/xrdb',XRDBFLAGS='-nocpp',XSETROOT='/usr/X11/bin/xsetroot',XMODMAP='/usr/X11/bin/xmodmap')
text=subprocess.check_output([cc,'-E','-P','-x','c','-undef','-DP9_LOCAL_SESSION',*[f'-D{k}={v}' for k,v in macros.items()],source],text=True)
text=re.sub(r'^(\s*)XCOMM *',r'\1# ',text,flags=re.M).replace('# !/','#!/').replace('@@','\\\n')
assert text.startswith('#!/bin/ksh\n') and 'XCOMM' not in text
p=pathlib.Path(output);p.parent.mkdir(parents=True,exist_ok=True);p.write_text(text);p.chmod(0o755)
