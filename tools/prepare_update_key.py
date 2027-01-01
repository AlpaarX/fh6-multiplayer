#!/usr/bin/env python3
"""Keep one publisher identity across releases; never package its private key."""
from pathlib import Path
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]
KEY = ROOT/'update-signing-key.pem'

def prepare():
    if not KEY.exists():
        if (ROOT/'build/update_public_key.h').exists() or (ROOT/'build/launcher-updates/latest.sig').exists():
            raise RuntimeError('Publisher key is missing: restore update-signing-key.pem; do not replace the installed publisher identity')
        fd = os.open(KEY, os.O_WRONLY|os.O_CREAT|os.O_EXCL, 0o600)
        os.close(fd)
        try:
            subprocess.run(['openssl','genpkey','-algorithm','RSA','-pkeyopt','rsa_keygen_bits:2048','-out',str(KEY)],check=True,stderr=subprocess.DEVNULL)
        except BaseException:
            KEY.unlink(missing_ok=True)
            raise
    modulus = subprocess.check_output(['openssl','rsa','-in',str(KEY),'-noout','-modulus'],stderr=subprocess.DEVNULL).decode().strip().split('=',1)[1]
    blob = bytes.fromhex(modulus)
    if len(blob) != 256:
        raise ValueError('Expected RSA-2048 publisher key')
    header = ROOT/'build/update_public_key.h'
    header.parent.mkdir(exist_ok=True)
    content = 'static const unsigned char publisher_modulus[256]={'+','.join(str(n) for n in blob)+'};\n'
    if header.exists() and header.read_text() != content:
        raise RuntimeError('Publisher key differs from the pinned updater identity')
    if not header.exists():
        header.write_text(content)

if __name__=='__main__':
    prepare()
