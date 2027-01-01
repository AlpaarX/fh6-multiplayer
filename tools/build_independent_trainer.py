#!/usr/bin/env python3
"""Build the trainer's private engine callback; no multiplayer hook or IPC."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    build = ROOT / 'build'
    objects = []
    for suffix in ('S', 'c'):
        out = build / ('trainer_independent_' + suffix + '.o')
        args = ['clang', '-Isrc', '-c', '-Oz', '-ffreestanding', '-fno-stack-protector', '-fno-builtin',
                '-fno-asynchronous-unwind-tables', '-fno-unwind-tables', '-fno-vectorize', '-fno-slp-vectorize',
                str(ROOT / 'src/trainer' / ('independent_hook.' + suffix)), '-o', str(out)]
        subprocess.run(args, cwd=ROOT, check=True)
        objects.append(out)
    script = build / 'trainer_independent.ld'
    script.write_text('SECTIONS { . = 0; .text : { *(.text*) *(.rodata*) } . = 8192; .control : { *(.trainer_control) } /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) } }')
    elf = build / 'trainer_independent.elf'
    subprocess.run(['ld.lld', '-T', str(script), '--entry=trainer_independent_start', *map(str, objects), '-o', str(elf)], check=True)
    assert not subprocess.check_output(['llvm-nm', '--undefined-only', str(elf)], text=True).strip()
    assert 'R_X86_64' not in subprocess.check_output(['llvm-readobj', '--relocations', str(elf)], text=True)
    symbols = {line.split()[2]: int(line.split()[0], 16) for line in subprocess.check_output(['llvm-nm', '-n', str(elf)], text=True).splitlines()
               if len(line.split()) == 3 and line.split()[2].startswith('trainer_independent_')}
    assert symbols['trainer_independent_control'] == 8208 and symbols['trainer_independent_active'] == 8200
    blob = build / 'trainer_independent.bin'
    subprocess.run(['llvm-objcopy', '-O', 'binary', str(elf), str(blob)], check=True)
    data = blob.read_bytes()
    header = '#pragma once\n' + ''.join(f'#define {name.upper()} {value}u\n' for name, value in symbols.items())
    header += 'static const unsigned char trainer_independent_bytes[]={' + ','.join(str(b) for b in data) + '};\n'
    (build / 'trainer_independent.h').write_text(header)
    print('Private trainer callback built:', len(data), 'bytes')


if __name__ == '__main__':
    main()
