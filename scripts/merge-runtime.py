#!/usr/bin/env python3
import pathlib, shutil, subprocess, sys, tempfile
out, newlib=map(pathlib.Path,sys.argv[1:])
archive=out/'lib/libpopugosrt.a'
archive.unlink(missing_ok=True)
subprocess.run(['ar','rcs',str(archive),*map(str,sorted((out/'obj').glob('*.o')))],check=True)
with tempfile.TemporaryDirectory(dir=out) as temp:
    temp=pathlib.Path(temp)
    subprocess.run(['ar','x',str(newlib/'libc.a')],cwd=temp,check=True)
    subprocess.run(['ar','x',str(newlib/'libm.a')],cwd=temp,check=True)
    for name in ('lock','getreent','errno'):
        (temp/f'libc_a-{name}.o').unlink(missing_ok=True)
    # Popug OS delivers real kernel signals; Newlib's process-local simulated
    # signal()/raise() object must not override the runtime backend.
    (temp/'libc_a-signal.o').unlink(missing_ok=True)
    objects=sorted(temp.glob('*.o'))
    subprocess.run(['ar','q',str(archive),*map(str,objects)],check=True)
subprocess.run(['ranlib',str(archive)],check=True)
# An accidental second allocator is a hard build error, not a link-order trick.
symbols=subprocess.check_output(['nm','--defined-only',str(archive)],text=True)
for name in ('malloc','free','calloc','realloc','_malloc_r','_free_r','__getreent','__errno'):
    count=sum(line.split()[-1:]==[name] for line in symbols.splitlines())
    assert count==1,(name,count)
# Rust std built before the public rename still requests this archive name.
# Keep an identical compatibility copy until that private ABI is migrated.
shutil.copyfile(archive, out/'lib/libfelixrt.a')
