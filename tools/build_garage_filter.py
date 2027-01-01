#!/usr/bin/env python3
"""Embed the exact native garage presentation adapter; it is never part of a release."""
import hashlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]
blob=(root/'build/garage-filter.dll').read_bytes()
rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
(root/'build/garage_filter_blob.h').write_text(
    f'#define GARAGE_FILTER_SHA L"{hashlib.sha256(blob).hexdigest()}"\n'
    'static const unsigned char garage_filter_blob[]={\n'+',\n'.join(rows)+'\n};\n')
