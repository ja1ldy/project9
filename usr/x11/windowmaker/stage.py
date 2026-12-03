from pathlib import Path
import sys

port = Path(__file__).resolve().parent
source = port / 'vendor/WindowMaker-0.96.0'
fontdeps = port / 'fontdeps/vendor'
root = Path(sys.argv[1])
build = Path(sys.argv[2])
share = 'usr/local/share/WindowMaker'
conf = 'usr/local/etc/WindowMaker'
programs = ('wmaker WPrefs wmaker.inst wmsetbg wdread wdwrite geticonset seticons '
            'wxcopy wxpaste wmagnify getstyle setstyle').split()


def write(name, data):
    target = root / name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)


def copy(path, name):
    write(name, path.read_bytes())


for program in programs:
    copy(build / program, 'usr/local/bin/' + program)
    (root / 'usr/local/bin' / program).chmod(0o755)

for name in ('WindowMaker', 'WMState', 'WMWindowAttributes', 'WMGLOBAL'):
    template = source / 'WindowMaker/Defaults' / (name if name == 'WMGLOBAL' else name + '.in')
    data = template.read_text().replace('#pkgdatadir#', '/' + share).replace('#pixmapdir#', '/' + share + '/Pixmaps')
    data = data.replace('#wprefs#', '/usr/local/bin/WPrefs').replace('#extension#', 'xpm')
    if name == 'WindowMaker':
        data = data.replace('DisableAnimations = NO;', 'DisableAnimations = YES;').replace('Superfluous = YES;', 'Superfluous = NO;')
        data = data.replace('ScreenCaptureKey = Print;', 'ScreenCaptureKey = None;')
    write(conf + '/' + name, data.encode())
copy(port / 'plmenu', conf + '/WMRootMenu')
copy(port / 'plmenu', share + '/plmenu')
for dirname, extensions in {'Icons': ('.xpm', '.png'), 'Pixmaps': ('.xpm', '.png'),
                            'Backgrounds': ('.jpeg',), 'Styles': ('.style',), 'Themes': ('.style',)}.items():
    for path in sorted((source / 'WindowMaker' / dirname).iterdir()):
        if path.is_file() and path.suffix in extensions:
            copy(path, share + '/' + dirname + '/' + path.name)
for name in ('Images.xpm', 'defaultIcon.xpm'):
    copy(source / 'WINGs/Resources' / name, 'usr/local/share/WINGs/' + name)
copy(source / 'WPrefs.app/WPrefs.xpm', 'usr/local/share/WPrefs/WPrefs.xpm')
for path in sorted((source / 'WPrefs.app/xpm').glob('*.xpm')):
    copy(path, 'usr/local/share/WPrefs/xpm/' + path.name)
for name in ('COPYING', 'COPYING.WTFPL', 'AUTHORS'):
    copy(source / name, 'usr/local/share/doc/windowmaker/' + name)
for name in ('fontconfig-2.15.0', 'libXrender-0.9.12', 'libXft-2.3.9', 'expat-2.11.0'):
    copy(fontdeps / name / 'COPYING', 'usr/local/share/doc/windowmaker/' + name + '-COPYING')
project = port.parents[2]
for path, name in (
        ('LICENSE', 'project9-LICENSE'),
        ('usr/x11/fvwm/vendor/libX11/COPYING', 'libX11-COPYING'),
        ('usr/x11/vendor/freetype/LICENSE.TXT', 'freetype-LICENSE'),
        ('usr/x11/vendor/freetype/docs/FTL.TXT', 'freetype-FTL'),
        ('usr/x11/vendor/freetype/docs/GPLv2.TXT', 'freetype-GPLv2'),
        ('usr/netsurf/deps/libpng/LICENSE', 'libpng-LICENSE'),
        ('usr/netsurf/deps/jpeg/LICENSE.md', 'jpeg-LICENSE'),
        ('usr/netsurf/deps/jpeg/README.ijg', 'jpeg-README.ijg'),
        ('usr/netsurf/deps/zlib/LICENSE', 'zlib-LICENSE')):
    copy(project / path, 'usr/local/share/doc/windowmaker/' + name)
for program in programs:
    if program == 'wmaker.inst':
        continue
    if program in ('wmaker', 'wmsetbg'):
        doc = (source / 'doc' / (program + '.in')).read_text()
        lines = [line for line in doc.splitlines() if not line.startswith('@USE_XINERAMA@')]
        doc = '\n'.join(lines).replace('@!HAVE_INOTIFY@', '').replace('@USE_ICCCM_WMREPLACE@', '')
        doc = doc.replace('@pkgconfdir@', '/' + conf).replace('@pkgdatadir@', '/' + share)
        write('usr/local/share/man/' + program + '.1', (doc + '\n').encode())
    else:
        copy(source / 'doc' / (program + '.1'), 'usr/local/share/man/' + program + '.1')
copy(port / 'wmaker.inst.1', 'usr/local/share/man/wmaker.inst.1')
