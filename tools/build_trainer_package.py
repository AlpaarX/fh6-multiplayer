#!/usr/bin/env python3
"""Package the standalone trainer; no multiplayer launcher, room or save provider."""
import hashlib
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    binary = (ROOT / 'build/ForzaTrainer.exe').read_bytes()
    readme = '''FORZA TRAINER - STANDALONE

1. Start the supported game and enter Horizon Solo free roam.
2. Double-click ForzaTrainer.exe. No server or multiplayer launcher is required.
3. Press F6 for the menu. Arrows select/change; Enter applies; Escape goes back.
4. Press F8 to stop and restore temporary controls. Resume free roam if cleanup waits.

Features: money, time of day, weather, airbreak, and temporary local NPC controls.
Money changes the profile currently loaded by the game and is saved normally.
Logs: %LOCALAPPDATA%\\ForzaTrainer\\trainer.log.

This is a separate application and can run alongside multiplayer. No special
multiplayer client support is needed. F7 is left available to other applications.
This ZIP contains no multiplayer server, room credentials, database or save adapter.
'''
    archive = ROOT / 'build/forza-trainer-windows.zip'
    temporary = archive.with_suffix('.zip.tmp')
    with zipfile.ZipFile(temporary, 'w', zipfile.ZIP_DEFLATED) as out:
        out.writestr('ForzaTrainer/ForzaTrainer.exe', binary)
        out.writestr('ForzaTrainer/README.txt', readme)
        out.writestr('ForzaTrainer/SHA256.txt', hashlib.sha256(binary).hexdigest() + '  ForzaTrainer.exe\n')
    temporary.replace(archive)
    print(f'Standalone trainer: {archive} ({archive.stat().st_size} bytes)')


if __name__ == '__main__':
    main()
