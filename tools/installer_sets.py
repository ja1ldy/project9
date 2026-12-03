# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

from pathlib import PurePosixPath

# order is also extraction order; parent directories precede dependent sets
SETS = ('base', 'editors', 'network', 'x11', 'xterm', 'wmaker', 'fvwm',
        'browser', 'utilities', 'manuals', 'oksh', 'sdk')
DEPS = {'xterm': {'x11'}, 'wmaker': {'x11', 'xterm'},
        'fvwm': {'x11', 'xterm'}, 'browser': {'network'}}


def under(path, prefix):
    return path == prefix or path.startswith(prefix + '/')


def component(path):
    if under(path, 'usr/share/man') or path in ('bin/man', 'bin/apropos'):
        return 'manuals'
    if path == 'bin/oksh':
        return 'oksh'
    if path in ('usr/bin/' + n for n in ('nvi', 'neatvi', 'vi', 'ex', 'view')):
        return 'editors'
    if path in ('bin/' + n for n in ('ifconfig', 'netping', 'route', 'ping', 'host',
                                    'nc', 'httpget', 'netstat', 'wget', 'traceroute',
                                    'ftp', 'httpsget', 'pkgfetch')):
        return 'network'
    if path == 'usr/X11/bin/xterm':
        return 'xterm'
    if path == 'etc/fvwmrc' or path == 'usr/X11/bin/fvwm':
        return 'fvwm'
    if (any(under(path, p) for p in ('etc/WindowMaker', 'usr/X11/share/WINGs',
                                    'usr/X11/share/WPrefs', 'usr/X11/share/WindowMaker'))
            or path in ('usr/X11/bin/' + n for n in ('WPrefs', 'geticonset', 'getstyle',
                           'seticons', 'setstyle', 'wdread', 'wdwrite', 'wmagnify',
                           'wmaker', 'wmaker.inst', 'wmsetbg', 'wxcopy', 'wxpaste'))):
        return 'wmaker'
    if (any(under(path, p) for p in ('usr/X11', 'etc/X11', 'etc/fonts',
                                    'usr/share/fonts', 'tmp/.X11-unix'))
            or path == 'root/.xinitrc'):
        return 'x11'
    if path == 'bin/netsurf' or under(path, 'usr/share/netsurf'):
        return 'browser'
    if path == 'usr/bin/top' or path in ('bin/' + n for n in (
            'pfetch', 'stability', 'ttytest', 'usertests', 'v02test', 'v03test',
            'cursestest', 'duktest', 'nsfbtest', 'imgtest', 'jpegtest', 'webptest',
            'nscoretest', 'openssltest', 'curltest')):
        return 'utilities'
    return 'base'


def split_sets(listing):
    result = {name: {} for name in SETS[:-1]}
    for path, kind in listing.items():
        group = component(path)
        result[group][path] = kind
        for parent in PurePosixPath(path).parents:
            if str(parent) == '.':
                break
            p = str(parent)
            if listing.get(p) != 'd' or component(p) not in {'base', group} | DEPS.get(group, set()):
                raise ValueError(f'{group}: missing parent dependency for {path}: {p}')
    if any(not entries for entries in result.values()):
        raise ValueError('empty installation component')
    return result


def estimate(stage, listing):
    # conservative 4 KiB allocation budget, including directory growth and indirect blocks
    blocks = 0
    for path, kind in listing.items():
        n = (stage.joinpath(path).stat().st_size + 4095) // 4096 if kind == 'f' else 1
        blocks += n + 1 + (n + 1023) // 1024 + (n + 1048575) // 1048576
    if not 0 < blocks <= 262144 or not 0 < len(listing) <= 65536:
        raise ValueError('installation set exceeds estimator limits')
    return blocks, len(listing)
