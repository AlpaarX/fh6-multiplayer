"""Embed the launcher-triggered startup adapter; does not load it."""
import hashlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]
blob=(root/'build/startup-native.dll').read_bytes()
rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
(root/'build/startup_native_blob.h').write_text(f'#define STARTUP_NATIVE_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char startup_native_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
