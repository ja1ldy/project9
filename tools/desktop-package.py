# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from mkpkg import build, identity
from release import verify_elf


def payload(name, stage):
    common = Path('usr/x11')
    if name == 'tinyx':
        return {'bin/tinyx': stage / 'x11/tinyx'}
    if name == 'fvwm':
        return {'bin/fvwm': stage / 'x11/fvwm',
                'share/fvwm/fvwmrc': Path('rootfs/etc/fvwmrc')}
    if name == 'xbase':
        return {'bin/xinit': stage / 'xbase/xinit',
                'bin/startx': common / 'packages/startx',
                'share/X11/xinit/xinitrc': common / 'packages/xinitrc',
                'share/X11/xinit/xserverrc': common / 'packages/xserverrc',
                'share/X11/locale/locale.dir': common / 'fvwm/locale/locale.dir',
                'share/X11/locale/C/XLC_LOCALE': common / 'fvwm/locale/C/XLC_LOCALE',
                'share/fonts/truetype/DejaVuSansMono.ttf': common / 'fonts/DejaVuSansMono.ttf',
                'share/fonts/truetype/NOTICE': common / 'fonts/NOTICE'}
    raise ValueError('unknown desktop package')


def package(name, stage, revision, output):
    with tempfile.TemporaryDirectory(prefix='.desktop-', dir=output) as tmp:
        work = Path(tmp)
        local = work / 'root/usr/local'
        for dest, source in payload(name, stage).items():
            target = local / dest
            target.parent.mkdir(parents=True, exist_ok=True)
            if dest.startswith('bin/') and dest != 'bin/startx':
                verify_elf(source, source.read_bytes())
            elif dest == 'bin/startx' and not source.read_bytes().startswith(b'#!/bin/sh\n'):
                raise ValueError('invalid startx interpreter')
            shutil.copyfile(source, target)
            target.chmod(0o755 if dest.startswith('bin/') else 0o644)
        doc = local / 'share/doc' / name
        doc.mkdir(parents=True)
        shutil.copyfile('LICENSE', doc / 'LICENSE')
        shutil.copyfile(stage / 'x11/NOTICES', doc / 'NOTICES')
        (doc / 'SOURCE').write_text(
            f'source: https://github.com/ja1ldy/project9/tree/{revision}\n'
            f'build: make ARCH=i386 PKSH=legacy {name}-package\n')
        filename = identity(name, '1.0')
        build(work / 'root', name, '1.0', work / filename)
        (work / filename).replace(output / filename)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('name', choices=('tinyx', 'xbase', 'fvwm'))
    parser.add_argument('stage', type=Path)
    args = parser.parse_args()
    subprocess.run(['git', 'diff', 'HEAD', '--quiet'], check=True)
    if subprocess.check_output(['git', 'ls-files', '--others', '--exclude-standard']).strip():
        raise SystemExit('commit untracked source files before packaging')
    revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()
    output = args.stage / 'packages'
    output.mkdir(parents=True, exist_ok=True)
    package(args.name, args.stage, revision, output)
