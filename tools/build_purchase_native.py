#!/usr/bin/env python3
"""Embed the exact native purchase routing adapter; it is never part of a release."""
import hashlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]
blob=(root/'build/purchase-native.dll').read_bytes()
rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
(root/'build/purchase_native_blob.h').write_text(
    f'#define PURCHASE_NATIVE_SHA L"{hashlib.sha256(blob).hexdigest()}"\n'
    'static const unsigned char purchase_native_blob[]={\n'+',\n'.join(rows)+'\n};\n')
