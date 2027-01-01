"""Fail if the clean native build differs from its reviewed package lock."""
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    lock=json.loads((Path(__file__).parent/'toolchain.lock.json').read_text())
    installed=dict(line.split(' ',1) for line in subprocess.check_output(['pacman','-Q'],text=True).splitlines())
    if installed != lock['packages']:
        raise SystemExit('Toolchain package inventory differs from reviewed lock')
    for name,digest in lock['repositories'].items():
        path=Path('/var/lib/pacman/sync')/name
        if hashlib.sha256(path.read_bytes()).hexdigest()!=digest:
            raise SystemExit('Toolchain repository snapshot differs from reviewed lock')
    for path in ('/usr/include/wine/windows/windows.h','/usr/include/wine/msvcrt/stdint.h',
                 '/usr/lib/wine/x86_64-windows/libkernel32.a'):
        if not Path(path).is_file():
            raise SystemExit('Required Wine development files are absent')
    print('TOOLCHAIN_LOCK=PASS snapshot='+lock['snapshot']+' packages='+str(len(installed)))


if __name__=='__main__':main()
