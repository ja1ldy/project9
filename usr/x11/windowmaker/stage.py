from pathlib import Path
import shutil
import sys

port = Path(__file__).resolve().parent
source = port / 'vendor/WindowMaker-0.96.0'
fontdeps = port / 'fontdeps/vendor'
root = Path(sys.argv[1])
build = Path(sys.argv[2])
share = 'usr/X11/share/WindowMaker'
conf = 'etc/WindowMaker'
programs = ('wmaker WPrefs wmaker.inst wmsetbg wdread wdwrite geticonset seticons '
            'wxcopy wxpaste wmagnify getstyle setstyle').split()


def write(name, data):
    target = root / name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)


def copy(path, name):
    write(name, path.read_bytes())


for program in programs:
    copy(build / program, 'usr/X11/bin/' + program)
    (root / 'usr/X11/bin' / program).chmod(0o755)

for name in ('WindowMaker', 'WMState', 'WMWindowAttributes', 'WMGLOBAL'):
    template = source / 'WindowMaker/Defaults' / (name if name == 'WMGLOBAL' else name + '.in')
    data = template.read_text().replace('#pkgdatadir#', '/' + share).replace('#pixmapdir#', '/' + share + '/Pixmaps')
    data = data.replace('#wprefs#', '/usr/X11/bin/WPrefs').replace('#extension#', 'xpm')
    if name == 'WindowMaker':
        data = data.replace('DisableAnimations = NO;', 'DisableAnimations = YES;').replace('Superfluous = YES;', 'Superfluous = NO;')
        data = data.replace('ScreenCaptureKey = Print;', 'ScreenCaptureKey = None;')
    write(conf + '/' + name, data.encode())
copy(port / 'plmenu', conf + '/WMRootMenu')
copy(port / 'plmenu', share + '/plmenu')
copy(port / 'fonts.conf', 'etc/fonts/fonts.conf')
for dirname, extensions in {'Icons': ('.xpm', '.png'), 'Pixmaps': ('.xpm', '.png'),
                            'Backgrounds': ('.jpeg',), 'Styles': ('.style',), 'Themes': ('.style',)}.items():
    for path in sorted((source / 'WindowMaker' / dirname).iterdir()):
        if path.is_file() and path.suffix in extensions:
            copy(path, share + '/' + dirname + '/' + path.name)
for name in ('Images.xpm', 'defaultIcon.xpm'):
    copy(source / 'WINGs/Resources' / name, 'usr/X11/share/WINGs/' + name)
copy(source / 'WPrefs.app/WPrefs.xpm', 'usr/X11/share/WPrefs/WPrefs.xpm')
for path in sorted((source / 'WPrefs.app/xpm').glob('*.xpm')):
    copy(path, 'usr/X11/share/WPrefs/xpm/' + path.name)
for name in ('COPYING', 'COPYING.WTFPL', 'AUTHORS'):
    copy(source / name, 'usr/share/doc/windowmaker/' + name)
for name in ('fontconfig-2.15.0', 'libXrender-0.9.12', 'libXft-2.3.9', 'expat-2.11.0'):
    copy(fontdeps / name / 'COPYING', 'usr/share/doc/windowmaker/' + name + '-COPYING')
for program in programs:
    if program == 'wmaker.inst':
        continue
    if program in ('wmaker', 'wmsetbg'):
        doc = (source / 'doc' / (program + '.in')).read_text()
        lines = [line for line in doc.splitlines() if not line.startswith('@USE_XINERAMA@')]
        doc = '\n'.join(lines).replace('@!HAVE_INOTIFY@', '').replace('@USE_ICCCM_WMREPLACE@', '')
        doc = doc.replace('@pkgconfdir@', '/' + conf).replace('@pkgdatadir@', '/' + share)
        write('usr/share/man/' + program + '.1', (doc + '\n').encode())
    else:
        copy(source / 'doc' / (program + '.1'), 'usr/share/man/' + program + '.1')
copy(port / 'wmaker.inst.1', 'usr/share/man/wmaker.inst.1')
