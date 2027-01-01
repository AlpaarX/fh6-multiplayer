#!/usr/bin/env python3
"""Extract the existing native stock preparation for the garage DLL link."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'src/vehicles/remote_model.c').read_text()
prefix, separator, _ = source.partition('/* Diagnostic motion callable')
if not separator or 'spawn_prepare_remote' not in prefix or 'spawn_move_continuous' in prefix:
    raise SystemExit('Stock preparation extraction boundary differs')
prefix = prefix.replace('#define NATIVE_MAP_IMPLEMENTATION\n', '')
(ROOT / 'build/garage_stock_prepare.c').write_text(
    '/* Generated from unchanged stock preparation in remote_model.c. */\n' + prefix)
