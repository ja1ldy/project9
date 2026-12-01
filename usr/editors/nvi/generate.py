from pathlib import Path
import re
import subprocess
import sys

src, out = map(Path, sys.argv[1:3])
out.mkdir(parents=True, exist_ok=True)
for name in ('cl', 'common', 'ex', 'vi'):
    lines = []
    for path in sorted((src / name).glob('*.c')):
        lines += re.findall(r'^ \* PUBLIC: (.*)$', path.read_text(errors='surrogateescape'), re.M)
    (out / (name + '_extern.h')).write_text('\n'.join(lines) + '\n')
for directory, stem, source, target in [('common', 'options', 'options.c', 'options_def.h'), ('ex', 'ex', 'ex_cmd.c', 'ex_def.h')]:
    (out / target).write_bytes(subprocess.check_output(['awk', '-f', str(src / directory / (stem + '.awk')), str(src / directory / source)]))
version = re.search(r'version ([^)]*)\)', (src / 'README').read_text()).group(1)
(out / 'version.h').write_text('#define VI_VERSION "' + version + '"\n')
(out / 'config.h').write_text('#define HAVE_PTY_H 1\n#define HAVE_TERM_H 1\n')
paths = (src / 'files/pathnames.h.in').read_text().replace('@vi_cv_path_preserve@', '/var/tmp/vi.recover/').replace('@vi_cv_path_msgcat@', '/usr/share/vi/catalog/')
(out / 'pathnames.h').write_text(paths)
