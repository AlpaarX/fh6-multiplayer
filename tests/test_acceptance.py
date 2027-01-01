"""Synthetic evidence validates collector behavior; never constitutes a live run."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from tools import acceptance

ROOT = Path(__file__).resolve().parents[1]
CLEAN = ('SPAWN_RESULT mode=6 ready=yes removed=yes original_code=yes '
         'callback_original=yes allocation_released=yes survived_1s=yes')
CAP = 'NETWORK_CAPABILITIES version=1 world_control=yes authorization_renewal=yes'
A = '\n'.join([CAP, 'NETWORK_READY peer=1 relay=secret-address:20067 authenticated=yes',
               'WORLD_POLICY_LOCAL flags=1 status=1', 'NETWORK_PEER_JOINED peer=2 car_id=4222',
               'SPAWN_READY verified=yes owner=0xsecret',
               'NETWORK_AUTH_RENEWED native_session=preserved',
               'NETWORK_AUTH_RENEWED native_session=preserved',
               'NETWORK_LOCAL_UNAVAILABLE waiting=yes', 'NETWORK_LOCAL_READY',
               'NETWORK_PEER_LEFT', CLEAN, 'NETWORK_WAITING remote_vehicle_work=idle',
               'NETWORK_PEER_JOINED peer=2 car_id=1215', 'SPAWN_READY verified=yes',
               'SESSION_EVENT server-stopped', CLEAN, 'SESSION_EVENT session-stopped'])
B_FIRST = '\n'.join([CAP, 'NETWORK_READY peer=2 authenticated=yes', 'NETWORK_PEER_JOINED peer=1',
                     'SPAWN_READY verified=yes', 'NETWORK_AUTH_RENEWED native_session=preserved',
                     'NETWORK_AUTH_RENEWED native_session=preserved', CLEAN, 'SESSION_EVENT session-stopped'])
B_FINAL = '\n'.join([CAP, 'NETWORK_READY peer=2 authenticated=yes', 'NETWORK_PEER_JOINED peer=1',
                     'SPAWN_READY verified=yes', 'SESSION_EVENT server-stopped', CLEAN, 'SESSION_EVENT session-stopped'])
SERVER = '\n'.join(json.dumps(e) for e in [
    {'event': 'server_ready', 'protocol': 2, 'mode': 'authenticated', 'session': 'private-server-id'},
    {'event': 'membership_changed', 'players': 1}, {'event': 'membership_changed', 'players': 2},
    {'event': 'membership_changed', 'players': 1}, {'event': 'membership_changed', 'players': 2},
    {'event': 'server_stopped', 'players': 2}])


class AcceptanceTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix='fh6-acceptance-fixtures-')
        self.addCleanup(self.directory.cleanup)
        self.base = Path(self.directory.name)
        self.build = self.base / 'client.exe'
        binary = bytearray(256)
        binary[:2] = b'MZ';binary[60:64] = (128).to_bytes(4, 'little');binary[128:132] = b'PE\0\0'
        self.build.write_bytes(binary)
        self.record = acceptance.new_record('synthetic-test-only', self.build)
        self.a = self.write('a.log', A)
        self.b1 = self.write('b1.log', B_FIRST)
        self.b2 = self.write('b2.log', B_FINAL)
        self.server = self.write('server.log', SERVER)

    def write(self, name, text):
        path = self.base / name
        path.write_text(text, encoding='utf-8')
        return path

    def attest(self):
        for check in acceptance.CHECKS:
            acceptance.record_attestation(self.record, check, 'pass', acceptance.MIN_SECONDS.get(check, 0))

    def report(self):
        return acceptance.make_report(self.record, [self.a], [self.b1, self.b2], [self.server])

    def test_complete_machine_evidence_still_requires_explicit_manual_observations(self):
        before = self.report()
        self.assertEqual(before['status'], 'pending')
        self.assertTrue(all(c['machine_evidence'] == 'present' for c in before['checks'].values()))
        self.attest()
        self.assertEqual(self.report()['status'], 'pass')
        self.assertEqual(self.record['build_sha256'], hashlib.sha256(self.build.read_bytes()).hexdigest())
        self.assertEqual(self.report()['capability_evidence'], 'present')
        self.assertEqual(self.record['schema'], 2)

    def test_missing_logs_and_visual_or_duration_confirmation_never_inferred(self):
        self.attest()
        self.assertEqual(acceptance.make_report(self.record)['status'], 'pending')
        for check, minimum in acceptance.MIN_SECONDS.items():
            with self.subTest(check=check), self.assertRaises(acceptance.EvidenceError):
                acceptance.record_attestation(self.record, check, 'pass', minimum-1)
        del self.record['attestations']['two_pc_build_and_driving']
        report = self.report()
        self.assertEqual(report['checks']['two_pc_build_and_driving']['status'], 'pending')
        self.assertEqual(report['status'], 'pending')

    def test_renewals_cannot_be_summed_across_readmissions(self):
        self.attest()
        self.b1.write_text(B_FIRST.replace('NETWORK_AUTH_RENEWED native_session=preserved\n', '', 1))
        self.b2.write_text(B_FINAL.replace('SPAWN_READY verified=yes',
            'SPAWN_READY verified=yes\nNETWORK_AUTH_RENEWED native_session=preserved'))
        report = self.report()
        self.assertEqual(report['checks']['renewals_no_disruption']['status'], 'pending')
        merged = self.write('merged.log', self.b1.read_text()+'\n'+self.b2.read_text())
        report = acceptance.make_report(self.record, [self.a], [merged], [self.server])
        self.assertEqual(report['status'], 'fail')
        self.assertIn('multiple_admissions_split_log_by_helper_run', json.dumps(report))

    def test_stale_cleanup_cannot_certify_last_resource_owning_cycle(self):
        self.attest()
        lines = A.splitlines()
        final_cleanup = max(i for i, line in enumerate(lines) if line.startswith('SPAWN_RESULT '))
        del lines[final_cleanup]
        self.a.write_text('\n'.join(lines))
        report = self.report()
        self.assertEqual(report['checks']['cleanup_survival']['status'], 'pending')
        self.a.write_text(A.replace('allocation_released=yes', 'allocation_released=NO', 1))
        self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(A.replace(CLEAN, 'SPAWN_RESULT allocation_released=NO', 1))
        self.assertEqual(self.report()['status'], 'fail')

    def test_explicit_policy_reset_auth_expiry_and_manual_failure_are_failures(self):
        self.attest()
        for marker in ['WORLD_POLICY_LOCAL flags=0 status=1',
                       'NETWORK_AUTH_EXPIRED reconnect_required=yes native_cleanup=requested',
                       'WORLD_POLICY_LOCAL flags=1 status=3']:
            with self.subTest(marker=marker):
                self.a.write_text(A.replace('NETWORK_PEER_LEFT', 'NETWORK_PEER_LEFT\n'+marker))
                self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(A)
        acceptance.record_attestation(self.record, 'pause_and_loading', 'fail', 0)
        self.assertEqual(self.report()['checks']['pause_and_loading']['status'], 'fail')

    def test_fixtures_legacy_duplicate_sources_and_out_of_session_renewals_are_rejected(self):
        self.attest()
        for marker in ['AUTH_NATIVE_TRANSPORT_LOOPBACK=PASS', 'SESSION_FIXTURE_SOMETHING=PASS', 'fixture=yes']:
            with self.subTest(marker=marker):
                self.a.write_text(A+'\n'+marker)
                self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(A.replace('authenticated=yes', 'authenticated=no'))
        self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(A+'\nNETWORK_AUTH_RENEWED native_session=preserved')
        self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(CLEAN+'\n'+A)
        self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(A)
        self.b1.write_text(B_FIRST.replace('NETWORK_READY peer=2', 'NETWORK_READY peer=1'))
        self.assertEqual(self.report()['status'], 'fail')
        self.b1.write_text(B_FIRST)
        report = acceptance.make_report(self.record, [self.a], [self.a], [self.server])
        self.assertEqual(report['status'], 'fail')

    def test_report_allowlist_drops_paths_addresses_tokens_and_unknown_log_fields(self):
        self.attest()
        secret = 'token-value-DO-NOT-COLLECT'
        self.a.write_text(A+'\nAuthorization: Bearer '+secret+'\n'+json.dumps({'key': secret}))
        self.server.write_text(SERVER+'\n'+json.dumps({'event': 'unrecognized', 'token': secret}))
        text = json.dumps(self.report())
        for private in [secret, 'secret-address', '0xsecret', 'private-server-id', str(self.base)]:
            self.assertNotIn(private, text)
        self.assertIn('sha256', text)

    def test_strict_record_schema_and_regular_file_bounds(self):
        bad = copy.deepcopy(self.record);bad['token'] = 'secret'
        with self.assertRaises(acceptance.EvidenceError):acceptance.validate_record(bad)
        bad = copy.deepcopy(self.record);bad['created_at'] = 'private-token'
        with self.assertRaises(acceptance.EvidenceError):acceptance.validate_record(bad)
        path = self.write('bad-record.json', '{"schema":1,"schema":1}')
        with self.assertRaises(acceptance.EvidenceError):acceptance.load_record(path)
        with self.assertRaises(acceptance.EvidenceError):acceptance.bounded_file(self.base, 100, 'source')
        self.a.write_text('x\n'*100001)
        with self.assertRaises(acceptance.EvidenceError):self.report()
        self.a.write_bytes(b'\xff')
        with self.assertRaises(acceptance.EvidenceError):self.report()

    def test_cli_is_read_only_for_inputs_and_pending_by_default(self):
        record = self.base / 'record.json';output = self.base / 'report.json'
        tool = ROOT / 'tools/acceptance.py'
        created = subprocess.run([sys.executable, str(tool), 'init', '--record', str(record),
            '--run-id', 'test', '--build', str(self.build)], capture_output=True, text=True)
        self.assertEqual(created.returncode, 0, created.stdout+created.stderr)
        current = json.loads(record.read_text())
        self.assertEqual(current['schema'], 2)
        self.assertEqual(current['required_capabilities'], acceptance.REQUIRED_CAPABILITIES)
        self.assertEqual(current['attestations'], {})
        before = self.a.read_bytes()
        report = subprocess.run([sys.executable, str(tool), 'report', '--record', str(record),
            '--client-a-log', str(self.a), '--output', str(output)], capture_output=True, text=True)
        self.assertEqual(report.returncode, 3, report.stdout+report.stderr)
        self.assertEqual(json.loads(output.read_text())['status'], 'pending')
        self.assertEqual(self.a.read_bytes(), before)
        overwrite = subprocess.run([sys.executable, str(tool), 'init', '--record', str(record),
            '--run-id', 'test', '--build', str(self.build)], capture_output=True, text=True)
        self.assertEqual(overwrite.returncode, 2)
        self.assertNotIn(str(self.base), overwrite.stdout)

    def test_current_capability_evidence_required_for_every_admission(self):
        self.attest()
        self.b1.write_text(B_FIRST.replace(CAP+'\n', ''))
        report = self.report()
        self.assertEqual(report['status'], 'pending')
        self.assertEqual(report['capability_evidence'], 'missing')
        self.assertTrue(all(c['machine_evidence'] == 'missing' for c in report['checks'].values()))
        # A matching marker in the later reconnect cannot supply the earlier admission.
        self.assertIn(CAP, self.b2.read_text())
        self.b1.write_text(B_FIRST.replace(CAP, CAP+'\nunrelated earlier attempt ended'))
        self.assertEqual(self.report()['status'], 'pending')
        self.b1.write_text(B_FIRST)
        self.assertEqual(self.report()['status'], 'pass')

    def test_capability_mismatch_late_duplicate_or_malformed_is_failure(self):
        self.attest()
        for marker in (CAP.replace('version=1', 'version=2'),
                       CAP.replace('world_control=yes', 'world_control=no'),
                       CAP.replace('authorization_renewal=yes', 'authorization_renewal=no'),
                       CAP+' version=1', 'NETWORK_CAPABILITIES version=private-secret'):
            with self.subTest(marker=marker):
                self.a.write_text(A.replace(CAP, marker))
                self.assertEqual(self.report()['status'], 'fail')
                self.assertNotIn('private-secret', json.dumps(self.report()))
        self.a.write_text(A.replace(CAP+'\n', '')+'\n'+CAP)
        self.assertEqual(self.report()['status'], 'fail')
        self.a.write_text(CAP+'\n'+A)
        self.assertEqual(self.report()['status'], 'fail')

    def test_prior_schema1_record_preserves_historical_scope_without_capabilities(self):
        self.attest()
        old = copy.deepcopy(self.record)
        old['schema'] = 1
        del old['required_capabilities']
        for path in (self.a, self.b1, self.b2):
            path.write_text(path.read_text().replace(CAP+'\n', ''))
        self.assertEqual(self.report()['status'], 'pending')
        report = acceptance.make_report(old, [self.a], [self.b1, self.b2], [self.server])
        self.assertEqual(report['status'], 'pass')
        self.assertEqual(report['schema'], 1)
        self.assertEqual(report['capability_evidence'], 'not-required-by-schema1-record')
        self.assertNotIn('required_capabilities', report)
        path = self.base/'old-record.json'
        acceptance.save_new(path, old)
        self.assertEqual(acceptance.load_record(path), old)

    def test_capability_requirement_is_strict_and_cannot_be_silently_disabled(self):
        for requirement in ({}, {'version': True, 'world_control': True, 'authorization_renewal': True},
                            {'version': 1, 'world_control': 1, 'authorization_renewal': True},
                            {'version': 2, 'world_control': True, 'authorization_renewal': True},
                            {'version': 1, 'world_control': True, 'authorization_renewal': False}):
            bad = copy.deepcopy(self.record)
            bad['required_capabilities'] = requirement
            with self.assertRaises(acceptance.EvidenceError):
                acceptance.validate_record(bad)
        bad = copy.deepcopy(self.record)
        del bad['required_capabilities']
        with self.assertRaises(acceptance.EvidenceError):
            acceptance.validate_record(bad)


if __name__ == '__main__':unittest.main()
