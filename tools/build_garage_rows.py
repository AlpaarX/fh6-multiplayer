#!/usr/bin/env python3
"""Embed the exact bounded read-only row observer; it is never part of a release."""
import hashlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]
blob=(root/'build/garage-rows.dll').read_bytes()
rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
(root/'build/garage_rows_blob.h').write_text(
    f'#define GARAGE_ROWS_SHA L"{hashlib.sha256(blob).hexdigest()}"\n'
    'static const unsigned char garage_rows_blob[]={\n'+',\n'.join(rows)+'\n};\n')
