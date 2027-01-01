"""Synthetic /proc and PE fixtures; no real process or game memory is opened."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

from tools import capture_profile_code as code


class ProfileCodeCaptureTests(unittest.TestCase):
    def test_garage_collection_access_candidates_are_fixed_to_known_code_region_and_fields(self):
        instructions=bytes.fromhex('48899bd0040000488d8f2805000048898fd1040000')
        found=list(code.garage_collection_access_candidates(instructions,0x4D60000))
        self.assertEqual([x['target'] for x in found],['car_select_collection','car_select_groups'])
        self.assertFalse(list(code.garage_collection_access_candidates(instructions,0x1000)))
    def test_fixed_garage_scene_names_include_sso_simd_loads_without_prefix_duplicates(self):
        base=0x1000;target=0x6536A78
        for prefix in (b'',b'\xf2',b'\x66',b'\xf3\x44'):
            instruction=prefix+b'\x0f\x10\x05'
            instruction+=struct.pack('<i',target-base-len(instruction)-4)
            found=list(code.garage_scene_type_candidates(instruction,base))
            self.assertEqual(len(found),1)
            self.assertEqual(found[0]['target'],'car_select_garage_pause_type_label')
            self.assertEqual(found[0]['instruction_hex'],instruction.hex())
        self.assertFalse(list(code.garage_scene_type_candidates(b'\x0f\x10\x05'+struct.pack('<i',99),base)))
    def test_stop_slot_search_requires_known_getter_and_bounded_distance(self):
        base = 0x1000
        getter = b'\xe8'+struct.pack('<i', 0xA03F80-base-5)
        slot = bytes.fromhex('ff9070010000')
        found = list(code.player_stop_getter_candidates(getter+b'\x90'*20+slot, base))
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0]['getter_rva'], base)
        self.assertEqual(found[0]['rva'], base+25)
        self.assertEqual(found[0]['kind'], 'virtual_slot_candidate')
        self.assertEqual(list(code.player_stop_getter_candidates(slot, base)), [])
        wrong = b'\xe8'+struct.pack('<i', 0xA03F81-base-5)
        self.assertEqual(list(code.player_stop_getter_candidates(wrong+slot, base)), [])
        self.assertEqual(list(code.player_stop_getter_candidates(getter+b'\x90'*160+slot, base)), [])

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='fh6-profile-code-test-')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.proc = self.root/'proc'; self.proc.mkdir()
        self.process = self.proc/'123'; self.process.mkdir()
        self.game = self.root/'forzahorizon6.exe'
        image = bytearray(4096)
        image[:2] = b'MZ'; struct.pack_into('<I', image, 60, 128)
        struct.pack_into('<4sHHI', image, 128, b'PE\0\0', 0x8664, 1, code.TIMESTAMP)
        struct.pack_into('<H', image, 148, 240)
        struct.pack_into('<H', image, 152, 0x20B)
        struct.pack_into('<Q', image, 176, code.BASE)
        struct.pack_into('<I', image, 208, code.IMAGE_SIZE)
        struct.pack_into('<II', image, 400, 0x6000000, 0x1000)
        struct.pack_into('<I', image, 428, 0x60000020)
        self.game.write_bytes(image)
        self.build = hashlib.sha256(image).hexdigest()
        self.identity = self.game.stat()
        self.process.joinpath('stat').write_text('123 (game with ) names) '+' '.join(['S']+['0']*18+['456'])+'\n')
        self.process.joinpath('cmdline').write_bytes(b'Z:\\private path\\forzahorizon6.exe\0--private-unused-token\0')
        device = f'{os.major(self.identity.st_dev):x}:{os.minor(self.identity.st_dev):x}'
        lines = [f'{code.BASE:x}-{code.BASE+4096:x} r--p 00000000 {device} {self.identity.st_ino} /private/game']
        with self.process.joinpath('mem').open('wb') as memory:
            memory.seek(code.BASE); memory.write(image)
            for index, (_, rva, size) in enumerate(code.WINDOWS):
                begin = (code.BASE+rva) & ~4095
                lines.append(f'{begin:x}-{begin+4096:x} r-xp 00001000 {device} {self.identity.st_ino} /private/game')
                memory.seek(code.BASE+rva); memory.write(bytes([0x90+index])*size)
        self.process.joinpath('maps').write_text('\n'.join(lines)+'\n')

    def capture(self):
        anchors = tuple((rva, bytes([0x90+index])*5) for index, (_, rva, _) in enumerate(code.WINDOWS))
        with patch.object(code, 'BUILD', self.build), patch.object(code, 'ANCHORS', anchors):
            return code.capture(123, self.game, proc=self.proc)

    def test_fixed_code_only_and_read_only_memory_flags(self):
        actual_open = os.open
        memory_opens = []
        def opened(path, flags, *args, **kwargs):
            if Path(path).name == 'mem':
                memory_opens.append(flags)
            return actual_open(path, flags, *args, **kwargs)
        with patch.object(code.os, 'open', side_effect=opened):
            result = self.capture()
        self.assertEqual(memory_opens, [os.O_RDONLY])
        self.assertEqual(result['bytes'], 736)
        self.assertEqual([(v['name'], v['rva'], v['size']) for v in result['windows']], list(code.WINDOWS))
        for index, window in enumerate(result['windows']):
            self.assertEqual(bytes.fromhex(window['code_hex']), bytes([0x90+index])*window['size'])
        encoded = json.dumps(result)
        for private in ('private path', 'unused-token', str(self.game), '/private/game'):
            self.assertNotIn(private, encoded)
        self.assertEqual(result['native_profile_switching'], 'not-established')

    def test_wrong_game_identity_refused_before_memory_open(self):
        with patch.object(code.os, 'open', side_effect=AssertionError('memory must remain closed')):
            with self.assertRaises(code.CaptureError):
                code.capture(123, self.game, proc=self.proc)
        self.process.joinpath('cmdline').write_bytes(b'launcher.exe\0')
        with patch.object(code.os, 'open', side_effect=AssertionError('memory must remain closed')):
            with self.assertRaises(code.CaptureError):
                self.capture()

    def test_nonexecutable_or_foreign_code_mapping_refused_before_memory(self):
        original = self.process.joinpath('maps').read_text()
        for changed in (original.replace('r-xp', 'rw-p'), original.replace(str(self.identity.st_ino), '999999999')):
            self.process.joinpath('maps').write_text(changed)
            with patch.object(code.os, 'open', side_effect=AssertionError('memory must remain closed')):
                with self.assertRaises(code.CaptureError):
                    self.capture()

    def test_protected_anonymous_code_requires_exact_runtime_anchors(self):
        original = self.process.joinpath('maps').read_text()
        lines = original.splitlines()
        for index in range(1, len(lines)):
            lines[index] = lines[index].replace(str(self.identity.st_ino), '0')
        self.process.joinpath('maps').write_text('\n'.join(lines)+'\n')
        self.assertEqual(self.capture()['bytes'], code.LIMIT)
        rva = code.WINDOWS[0][1]
        with self.process.joinpath('mem').open('r+b') as memory:
            memory.seek(code.BASE+rva); memory.write(b'bad!!')
        with self.assertRaises(code.CaptureError):
            self.capture()

    def test_split_code_window_validates_every_mapping(self):
        original = self.process.joinpath('maps').read_text().splitlines()
        fields = original[1].split()
        begin, end = (int(value, 16) for value in fields[0].split('-'))
        split = code.BASE+code.WINDOWS[0][1]+128
        left = [f'{begin:x}-{split:x}', *fields[1:]]
        right = [f'{split:x}-{end:x}', *fields[1:]]
        def write_segments(second):
            self.process.joinpath('maps').write_text('\n'.join(
                [original[0], ' '.join(left), ' '.join(second), *original[2:]])+'\n')
        write_segments(right)
        self.assertEqual(self.capture()['bytes'], code.LIMIT)
        for change in ('gap', 'overlap', 'permissions', 'foreign'):
            with self.subTest(change=change):
                changed = right.copy()
                if change == 'gap': changed[0] = f'{split+1:x}-{end:x}'
                if change == 'overlap': changed[0] = f'{split-1:x}-{end:x}'
                if change == 'permissions': changed[1] = 'rw-p'
                if change == 'foreign': changed[4] = '999999999'
                write_segments(changed)
                with patch.object(code.os, 'open', side_effect=AssertionError('memory must remain closed')):
                    with self.assertRaises(code.CaptureError):
                        self.capture()

    def test_namespace_device_alias_requires_exact_kernel_backing_path(self):
        lines = self.process.joinpath('maps').read_text().splitlines()
        fields = lines[0].split(); fields[3] = 'ff:ff'; lines[0] = ' '.join(fields)
        self.process.joinpath('maps').write_text('\n'.join(lines)+'\n')
        with self.assertRaises(code.CaptureError):
            self.capture()
        folder = self.process/'map_files'; folder.mkdir()
        folder.joinpath(f'{code.BASE:x}-{code.BASE+4096:x}').symlink_to(self.game)
        self.assertEqual(self.capture()['bytes'], code.LIMIT)
        folder.joinpath(f'{code.BASE:x}-{code.BASE+4096:x}').unlink()
        folder.joinpath(f'{code.BASE:x}-{code.BASE+4096:x}').symlink_to(self.root/'different.exe')
        with self.assertRaises(code.CaptureError):
            self.capture()

    def test_xref_candidates_use_only_named_sdk_targets(self):
        rva = 0x1000
        direct = b'\xe8'+struct.pack('<i', 0x5E0E35C-(rva+5))
        indirect = b'\xff\x15'+struct.pack('<i', 0x639D038-(rva+5+6))
        unrelated = b'\xe8'+struct.pack('<i', 0x1234-(rva+11+5))
        result = list(code.candidates(direct+indirect+unrelated, rva))
        self.assertEqual([(v['target'], v['kind']) for v in result], [('uninitialize', 'relative'), ('upload', 'indirect_iat')])
        self.assertEqual(list(code.candidates(b'\xe8\0\0\0\0', rva)), [])

    def test_task_service_scan_only_accepts_fixed_global_stores(self):
        rva = 0x1000
        store = b'\x48\x89\x05'+struct.pack('<i', 0xAAF29F8-(rva+7))
        result = list(code.task_service_store_candidates(store, rva))
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['target_rva'], 0xAAF29F8)
        for unrelated in (b'\x48\x8b'+store[2:],
                          b'\x48\x89\x05'+struct.pack('<i', 0xAAF2A00-(rva+7)),
                          store[:-1]):
            self.assertEqual(list(code.task_service_store_candidates(unrelated, rva)), [])

    def test_load_slot_candidates_require_fixed_getter_and_bounded_slot_110(self):
        rva = 0x2000
        getter = b'\xe8'+struct.pack('<i', 0xA03F80-(rva+5))
        for access in (b'\xff\x90\x10\x01\0\0', b'\x48\x8b\x91\x10\x01\0\0'):
            result = list(code.profile_load_dispatch_candidates(getter+b'\x90'*20+access, rva))
            self.assertEqual(len(result), 1)
            self.assertEqual(result[0]['getter_rva'], rva)
            self.assertEqual(result[0]['rva'], rva+25)
            self.assertEqual(result[0]['kind'], 'virtual_slot_candidate')
        for unrelated in (getter+b'\x90'*129+b'\xff\x90\x10\x01\0\0',
                          getter+b'\xff\x90\x08\x01\0\0',
                          b'\xe8\0\0\0\0\xff\x90\x10\x01\0\0',
                          getter+b'\xff\x90\x10\x01\0'):
            self.assertEqual(list(code.profile_load_dispatch_candidates(unrelated, rva)), [])

    def test_facade_selection_scan_requires_fixed_getter_and_slot(self):
        rva = 0x2000
        getter = b'\xe8'+struct.pack('<i', 0xA03F80-(rva+5))
        for access in (b'\xff\x50\x60', b'\x4c\x8b\x50\x60'):
            result = list(code.facade_selection_candidates(getter+access, rva))
            self.assertEqual(len(result), 1)
            self.assertEqual(result[0]['rva'], rva+5)
        for raw in (getter+b'\xff\x50\x68', b'\xe8\0\0\0\0\xff\x50\x60',
                    getter+b'\x90'*81+b'\xff\x50\x60'):
            self.assertEqual(list(code.facade_selection_candidates(raw, rva)), [])

    def test_load_tail_scan_accepts_forwarded_dispatch_only(self):
        result = list(code.profile_load_tail_candidates(b'\x48\xff\xa0\x10\x01\0\0', 0x2000))
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['rva'], 0x2001)
        for raw in (b'\xff\x90\x10\x01\0\0', b'\xff\xa0\x18\x01\0\0', b'\xff\xa0\x10\x01\0'):
            self.assertEqual(list(code.profile_load_tail_candidates(raw, 0x2000)), [])

    def test_direct_load_slot_scan_distinguishes_calls_from_fields_and_other_slots(self):
        setup = b'\x4c\x8d\x4c\x24\x20'
        raw = setup+b'\x48\x8b\x91\x10\x01\0\0\xff\x90\x08\x01\0\0\xff\x91\x10\x01\0\0'
        result = list(code.profile_load_slot_candidates(raw, 0x1000))
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['rva'], 0x1000+len(setup)+13)
        self.assertEqual(result[0]['argument_setup_rva'], 0x1000)
        self.assertEqual(result[0]['instruction_hex'], 'ff9110010000')
        self.assertEqual(list(code.profile_load_slot_candidates(raw[len(setup):], 0x1000)), [])
        self.assertEqual(list(code.profile_load_slot_candidates(setup+b'\x90'*97+raw[-6:], 0x1000)), [])
        access = b'\x48\x8b\x91\x10\x01\0\0'
        indirect = access+setup+b'\xff\xd2'
        result = list(code.profile_load_slot_candidates(indirect, 0x2000))
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['call_rva'], 0x2000+len(access)+len(setup))
        self.assertEqual(result[0]['evidence_end_rva'], 0x2000+len(indirect))
        for prefix in (0x49, 0x4d):
            extended = bytes([prefix])+indirect[1:]
            result = list(code.profile_load_slot_candidates(extended, 0x3000, extended_only=True))
            self.assertEqual(len(result), 1)
            self.assertEqual(result[0]['rva'], 0x3000)
        self.assertEqual(list(code.profile_load_slot_candidates(indirect, 0x3000, extended_only=True)), [])

    def test_streaming_scan_finds_boundary_call_without_exporting_whole_code(self):
        size = 4*1024*1024
        image = bytearray(self.game.read_bytes())
        struct.pack_into('<II', image, 400, size, 0x1000)
        self.game.write_bytes(image)
        device = f'{os.major(self.identity.st_dev):x}:{os.minor(self.identity.st_dev):x}'
        self.process.joinpath('maps').write_text(
            f'{code.BASE:x}-{code.BASE+4096:x} r--p 00000000 {device} {self.identity.st_ino} /private/game\n'
            f'{code.BASE+4096:x}-{code.BASE+4096+size:x} r-xp 00000000 00:00 0\n')
        data = bytearray(size)
        data[:5] = b'\x90'*5
        at = 1024*1024-2
        instruction = b'\xe8'+struct.pack('<i', 0x5E0E35C-(0x1000+at+5))
        data[at:at+5] = instruction
        lea_at = 2*1024*1024-6
        reference = b'\x48\x8d\x05'+struct.pack('<i', 0x5E0E35C-(0x1000+lea_at+7))
        data[lea_at:lea_at+7] = reference
        getter_at = 2*1024*1024-100
        getter = b'\xe8'+struct.pack('<i', 0xA03F80-(0x1000+getter_at+5))
        data[getter_at:getter_at+5] = getter
        load_at = 2*1024*1024+10
        data[load_at:load_at+7] = b'\x48\x8b\x91\x10\x01\0\0'
        data[load_at+7:load_at+14] = b'\x4c\x8d\x4c\x24\x20\xff\xd2'
        split_load_at = 1024*1024-20
        data[split_load_at:split_load_at+12] = b'\x48\x8b\x91\x10\x01\0\0\x4c\x8d\x4c\x24\x20'
        split_call_at = 1024*1024+4
        data[split_call_at:split_call_at+2] = b'\xff\xd2'
        subscription_at = 3*1024*1024-3
        subscription = b'\x41\xb8\x02\0\0\0\x90\x90\xb2\x03'
        data[subscription_at:subscription_at+len(subscription)] = subscription
        wrong_at = subscription_at+128
        wrong_subscription = b'\x41\xb8\x02\0\0\0\x90\xb2\x04'
        data[wrong_at:wrong_at+len(wrong_subscription)] = wrong_subscription
        with self.process.joinpath('mem').open('r+b') as memory:
            memory.seek(code.BASE); memory.write(image)
            memory.seek(code.BASE+0x1000); memory.write(data)
        with patch.object(code, 'BUILD', hashlib.sha256(image).hexdigest()), \
             patch.object(code, 'WINDOWS', (('synthetic', 0x1000, 16),)), \
             patch.object(code, 'ANCHORS', ((0x1000, b'\x90'*5),)):
            report = code.capture(123, self.game, proc=self.proc, scan=True)
            subscriptions = code.capture(123, self.game, proc=self.proc, scan=True,
                                         plan='profile_removal_subscriptions')
            loads = code.capture(123, self.game, proc=self.proc, scan=True,
                                 plan='profile_load_dispatch_callers')
            slot_calls = code.capture(123, self.game, proc=self.proc, scan=True,
                                      plan='profile_load_slot_calls')
        self.assertEqual(report['scanned_bytes'], size)
        self.assertEqual(len(report['windows']), 2)
        self.assertEqual(report['windows'][0]['rva'], 0x1000+at)
        self.assertEqual(report['windows'][0]['instruction_hex'], instruction.hex())
        self.assertEqual(report['windows'][0]['target'], 'uninitialize')
        self.assertEqual(report['windows'][1]['rva'], 0x1000+lea_at)
        self.assertEqual(report['windows'][1]['kind'], 'code_reference')
        self.assertEqual(report['bytes'], 256)
        self.assertEqual(report['instruction_boundaries'], 'not-established')
        self.assertEqual(subscriptions['scanned_bytes'], size)
        self.assertEqual(len(subscriptions['windows']), 1)
        self.assertEqual(subscriptions['windows'][0]['rva'], 0x1000+subscription_at)
        self.assertEqual(subscriptions['windows'][0]['kind'], 'argument_pattern')
        self.assertEqual(subscriptions['windows'][0]['instruction_hex'], subscription.hex())
        self.assertEqual(subscriptions['bytes'], 128)
        self.assertEqual(subscriptions['instruction_boundaries'], 'not-established')
        self.assertEqual(loads['scanned_bytes'], size)
        self.assertEqual(len(loads['windows']), 1)
        self.assertEqual(loads['windows'][0]['rva'], 0x1000+load_at)
        self.assertEqual(loads['windows'][0]['getter_rva'], 0x1000+getter_at)
        self.assertEqual(loads['bytes'], 128)
        self.assertEqual(len(slot_calls['windows']), 2)
        self.assertEqual(slot_calls['windows'][0]['rva'], 0x1000+split_load_at)
        self.assertEqual(slot_calls['windows'][0]['call_rva'], 0x1000+split_call_at)
        self.assertEqual(slot_calls['windows'][1]['rva'], 0x1000+load_at)
        self.assertEqual(slot_calls['windows'][1]['call_rva'], 0x1000+load_at+12)

    def test_process_replacement_and_loaded_header_change_refused(self):
        with patch.object(code, 'start_ticks', side_effect=[456, 457]):
            with self.assertRaises(code.CaptureError):
                self.capture()
        with self.process.joinpath('mem').open('r+b') as memory:
            memory.seek(code.BASE+208); memory.write(struct.pack('<I', code.IMAGE_SIZE+1))
        with self.assertRaises(code.CaptureError):
            self.capture()

    def test_short_or_noncode_window_refused(self):
        with self.process.joinpath('mem').open('r+b') as memory:
            memory.truncate(code.BASE+code.WINDOWS[-1][1]+1)
        with self.assertRaises(code.CaptureError):
            self.capture()
        image = bytearray(self.game.read_bytes())
        struct.pack_into('<I', image, 428, 0x40000040)
        with self.assertRaises(code.CaptureError):
            code.pe_identity(lambda offset, size: image[offset:offset+size])

    def test_inventory_omits_argv_and_never_opens_memory(self):
        other = self.proc/'456'; other.mkdir()
        other.joinpath('cmdline').write_bytes(b'launcher.exe\0secret\0')
        with patch.object(code.os, 'open', side_effect=AssertionError('memory must remain closed')):
            self.assertEqual(code.inventory(self.proc), [123])

    def test_report_new_path_permissions_and_bounded_cli_errors(self):
        report = self.root/'report.json'
        code.write_report(report, self.capture())
        self.assertEqual(report.stat().st_mode & 0o777, 0o600)
        original = report.read_bytes()
        with self.assertRaises(FileExistsError):
            code.write_report(report, {})
        self.assertEqual(report.read_bytes(), original)
        stdout, stderr = io.StringIO(), io.StringIO()
        with patch.object(code, 'capture', side_effect=OSError('/private/account-token')), redirect_stdout(stdout), redirect_stderr(stderr):
            result = code.main(['capture', '--pid', '123', '--game', str(self.game), '--output', str(report)])
        self.assertEqual(result, 2)
        self.assertNotIn('/private', stderr.getvalue())
        self.assertNotIn('Traceback', stderr.getvalue())
        self.assertEqual(stdout.getvalue(), '')


if __name__ == '__main__':
    unittest.main()
