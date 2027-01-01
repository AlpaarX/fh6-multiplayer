"""Publish immutable launcher releases and a signed, bounded INI manifest."""
import hashlib
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
from prepare_update_key import KEY, prepare

ROOT = Path(__file__).resolve().parents[1]
NAMES = ('launcher-ui.exe', 'fh6-client.exe')


def atomic_write(path, content):
    path = Path(path)
    fd, temporary = tempfile.mkstemp(prefix=path.name+'.', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as output:
            output.write(content)
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def publish(destination, gui, helper):
    prepare()
    blobs = (gui, helper)
    hashes = [hashlib.sha256(blob).hexdigest() for blob in blobs]
    version = hashlib.sha256(('FH6MP-release-1\n'+'\n'.join(hashes)).encode()).hexdigest()
    text = '[release]\nversion='+version+'\n'
    for name, blob, digest in zip(NAMES, blobs, hashes):
        if not 0 < len(blob) <= 16*1024*1024:
            raise ValueError('Release binary exceeds updater bounds')
        text += f'[{name}]\nsize={len(blob)}\nsha256={digest}\n'
    manifest = text.encode('ascii')
    signature = subprocess.run(['openssl','dgst','-sha256','-sign',str(KEY)], input=manifest, stdout=subprocess.PIPE,check=True).stdout
    destination = Path(destination)
    (destination/'releases').mkdir(parents=True,exist_ok=True)
    target = destination/'releases'/version
    if not target.exists():
        staging = Path(tempfile.mkdtemp(prefix='.staging-',dir=target.parent))
        try:
            for name, blob in zip(NAMES, blobs):
                (staging/name).write_bytes(blob)
            (staging/'release.ini').write_bytes(manifest)
            (staging/'release.sig').write_bytes(signature)
            staging.rename(target)
        finally:
            if staging.exists():
                shutil.rmtree(staging)
    else:
        for name, blob in zip(NAMES, blobs):
            if (target/name).read_bytes() != blob:
                raise RuntimeError('Immutable release was modified')
        if (target/'release.ini').read_bytes() != manifest or (target/'release.sig').read_bytes() != signature:
            raise RuntimeError('Existing release publisher identity differs')
    atomic_write(destination/'latest.ini',manifest)
    atomic_write(destination/'latest.sig',signature)
    return version
