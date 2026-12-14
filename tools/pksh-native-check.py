#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
"""Compile the real pksh sources against Project9, never host OS headers."""
import pathlib, shutil, subprocess, sys
cc=sys.argv[1]; build=pathlib.Path(sys.argv[2]).resolve()
source=pathlib.Path('usr/bin/pksh').resolve(); work=build/'pksh-native'; work.mkdir(parents=True,exist_ok=True)
(work/'ksh').unlink(missing_ok=True)
shutil.copyfile(source/'pconfig.project9.h',work/'pconfig.h')
inc=subprocess.check_output([cc,'-print-file-name=include'],text=True).strip()
flags=['-std=gnu11','-m64','-O2','-ffreestanding','-fno-pie','-fno-pic','-fno-stack-protector','-mno-red-zone','-nostdinc','-isystem',inc,'-I'+str(build/'root/usr/include'),'-I'+str(work),'-I'+str(source),'-U__linux__','-U__linux','-Ulinux','-D__project9__','-DEMACS','-DVI','-Werror=implicit-function-declaration','-Werror=incompatible-pointer-types']
# these upstream fallbacks duplicate already provided native libc symbols
skip={'reallocarray.c','strlcpy.c','strlcat.c'}
objects=[]; failures=[]
for path in sorted(source.glob('*.c')):
    if path.name in skip: continue
    obj=work/(path.stem+'.o'); obj.unlink(missing_ok=True)
    r=subprocess.run([cc,*flags,'-c',str(path),'-o',str(obj)],text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    (work/(path.stem+'.log')).write_text(r.stdout)
    if r.returncode: failures.append(path.name)
    else: objects.append(obj)
    first=next((l.strip() for l in r.stdout.splitlines() if 'error:' in l),'')
    print(path.name+': '+('BLOCKED: '+first if r.returncode else 'compiled'))
print(f'pksh native source compilation: {len(objects)} passed, {len(failures)} blocked')
if failures:
    print('native executable not built; full diagnostics: '+str(work))
    sys.exit(1)
# all real objects must link against the native archives, not a hosted runtime
link=[cc,'-m64','-nostdlib','-static','-no-pie','-Wl,-T,user/user.ld','-Wl,--build-id=none','-o',str(work/'ksh'),str(build/'root/usr/lib/crt0.o'),*map(str,objects),str(build/'root/usr/lib/libc.a'),str(build/'root/usr/lib/libm.a'),'-lgcc']
r=subprocess.run(link,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT);(work/'link.log').write_text(r.stdout)
if r.returncode: print('native link blocked: '+str(work/'link.log'));sys.exit(r.returncode)
print('native pksh linked (not installed or runtime-tested): '+str(work/'ksh'))
