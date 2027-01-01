"""Build and relocate the actual staged diagnostic; never opens the game."""
from pathlib import Path
import re
import shutil
import subprocess
import unittest

from tools.build_skid_probe import ROOT, stage_probe


class SkidProbeBuildTests(unittest.TestCase):
    def test_staged_fixed_layout_and_relocated_callback(self):
        stage=stage_probe()
        self.addCleanup(shutil.rmtree,stage)
        subprocess.run(['python3',str(stage/'tools/build_spawn_hook.py'),'--module'],
                       check=True,capture_output=True,text=True,timeout=30)
        header=(stage/'build/module_hook.h').read_text()
        def value(name):
            return int(re.search(r'#define MODULE_'+name+r' (\d+)u',header)[1])
        self.assertEqual((value('RESUME'),value('ACTIVE'),value('CONTEXT'),value('AUDIO_CONTROL'),value('WORLD_CONTROL')),
                         (4096,4132,4352,28672,29696))
        self.assertLessEqual(value('SKID_PROBE')+1088,32768)
        sections=subprocess.check_output(['llvm-readobj','--sections',str(stage/'build/module_hook.elf')],text=True)
        remote=re.search(r'Name: \.remote .*?Address: 0x([0-9A-Fa-f]+).*?Size: (\d+)',sections,re.S)
        self.assertIsNotNone(remote)
        self.assertLessEqual(int(remote[1],16)+int(remote[2]),28672)
        executable=stage/'build/test_skid_probe_callback'
        subprocess.run(['clang','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread',
                        '-I'+str(stage),'-I'+str(stage/'src'),str(ROOT/'tests/test_skid_probe_callback.c'),
                        '-o',str(executable)],check=True,capture_output=True,text=True,timeout=30)
        result=subprocess.run([str(executable),str(ROOT/'tests/fixtures/world-skids-20261104.bin')],
                              check=True,capture_output=True,text=True,timeout=10)
        self.assertIn('SKID_PROBE_RELOCATED_CALLBACK=PASS',result.stdout)
        entry_fixture=stage/'build/test_skid_probe_entry'
        subprocess.run(['clang','-std=c11','-O2','-Wall','-Wextra','-Werror',
                        '-I'+str(stage/'src'),str(ROOT/'tests/test_skid_probe_entry.c'),
                        '-o',str(entry_fixture)],check=True,capture_output=True,text=True,timeout=30)
        result=subprocess.run([str(entry_fixture)],check=True,capture_output=True,text=True,timeout=10)
        self.assertIn('SKID_PROBE_ENTRY_REFUSAL_BEFORE_SIDE_EFFECTS=PASS',result.stdout)


if __name__=='__main__':
    unittest.main()
