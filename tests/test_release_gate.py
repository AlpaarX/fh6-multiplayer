"""Offline release evidence, artifact integrity, and temporary-key signature checks."""
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from release import client_release, server_release
from release.evidence import source_digest
from release.gate import GateError, verify
from server.package import FILES

ROOT=Path(__file__).resolve().parents[1]


class ReleaseGateTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='fh6-release-gate-')
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        (self.root/'Makefile').write_text('fixture-source\n')
        for name in FILES:
            target=self.root/'server'/name;target.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(ROOT/'server'/name,target)
        self.launcher=self.root/'gui.exe';self.launcher.write_bytes(b'production-gui-fixture')
        self.helper=self.root/'helper.exe';self.helper.write_bytes(b'production-helper-fixture')
        self.client=self.root/'client.zip';self.client.write_bytes(client_release.release_bytes('0.1.0-test',self.launcher,self.helper))
        self.server=self.root/'server.zip'
        with patch.object(server_release,'ROOT',self.root/'server'):
            self.server.write_bytes(server_release.release_bytes('0.1.0-test'))
        fingerprint=source_digest(self.root)
        self.source=self.root/'source-receipt.json'
        self.native=self.root/'native-receipt.json'
        self.source.write_text(json.dumps(dict(schema=1,mode='source',outcome='pass',source_sha256=fingerprint,
                                               tests=4,skipped=0,failures=0,errors=0)))
        self.native.write_text(json.dumps(dict(schema=1,mode='native',outcome='pass',source_sha256=fingerprint,
                                               binaries={'launcher-ui.exe':hashlib.sha256(self.launcher.read_bytes()).hexdigest(),
                                                         'fh6-client.exe':hashlib.sha256(self.helper.read_bytes()).hexdigest()})))

    def gate(self,**kwargs):
        return verify(self.client,self.server,self.source,self.native,root=self.root,**kwargs)

    def edit_archive(self,path,operation):
        with zipfile.ZipFile(path) as archive:
            files={name:archive.read(name) for name in archive.namelist()}
        operation(files)
        with zipfile.ZipFile(path,'w') as archive:
            for name,data in files.items():archive.writestr(name,data)

    def test_matched_current_pair_and_receipts_are_review_ready_not_live_or_published(self):
        result=self.gate()
        self.assertEqual((result['status'],result['version']),('review-ready','0.1.0-test'))
        self.assertFalse(result['signed']);self.assertFalse(result['detached_signatures_verified'])
        self.assertEqual(result['live_acceptance'],'not-established')
        self.assertEqual(result['publication'],'not-performed')

    def test_wrong_version_hash_and_signed_marker_are_refused(self):
        original=self.server.read_bytes()
        def version(files):
            value=json.loads(files['release.json']);value['version']='0.2.0';files['release.json']=json.dumps(value).encode()
        self.edit_archive(self.server,version)
        with self.assertRaisesRegex(GateError,'versions'):self.gate()
        self.server.write_bytes(original)
        self.edit_archive(self.server,lambda files:files.__setitem__('server/auth.py',b'tampered'))
        with self.assertRaisesRegex(GateError,'hash mismatch'):self.gate()
        self.server.write_bytes(original)
        def signed(files):
            value=json.loads(files['release.json']);value['signed']=True;files['release.json']=json.dumps(value).encode()
        self.edit_archive(self.server,signed)
        with self.assertRaisesRegex(GateError,'manifest'):self.gate()

    def test_stale_failed_or_wrong_binary_receipts_are_refused(self):
        original=self.source.read_bytes()
        value=json.loads(original);value['outcome']='fail';self.source.write_text(json.dumps(value))
        with self.assertRaisesRegex(GateError,'failed'):self.gate()
        self.source.write_bytes(original)
        value=json.loads(self.native.read_text());value['binaries']['fh6-client.exe']='0'*64
        self.native.write_text(json.dumps(value))
        with self.assertRaisesRegex(GateError,'binary'):self.gate()
        (self.root/'Makefile').write_text('changed-after-checks')
        with self.assertRaisesRegex(GateError,'stale'):self.gate()

    def test_malformed_receipt_fields_are_refused_without_tracebacks(self):
        for path, field, invalid in (
                (self.native, 'binaries', [[], None, {}, {'launcher-ui.exe': True},
                    {'launcher-ui.exe': 'x'*64, 'fh6-client.exe': '0'*64}]),
                (self.source, 'schema', [True, 1.0]),
                (self.native, 'schema', [True, 1.0]),
                (self.source, 'tests', [True, 0, 4.0]),
                (self.source, 'skipped', ['0', False, -1, 5]),
                (self.source, 'failures', [False, 0.0]),
                (self.source, 'errors', [False, 0.0])):
            original=path.read_bytes()
            for value in invalid:
                with self.subTest(field=field,value=value):
                    receipt=json.loads(original);receipt[field]=value
                    path.write_text(json.dumps(receipt))
                    with self.assertRaises(GateError):self.gate()
            path.write_bytes(original)
        receipt=json.loads(self.native.read_text());receipt['operator_note']='additive metadata'
        self.native.write_text(json.dumps(receipt))
        self.assertEqual(self.gate()['status'],'review-ready')

    def test_manifest_numeric_types_are_exact(self):
        for path, field in ((self.client,'protocols'),(self.server,'supported_protocols')):
            original=path.read_bytes()
            for target, value in (('schema',True),('capacity',2.0),('capacity',True),
                                  (field,[True,2]),(field,[1,2.0]),(field,{'1':1,'2':2})):
                with self.subTest(component=path.name,field=target,value=value):
                    def malformed(files):
                        manifest=json.loads(files['release.json'])
                        if target=='schema':manifest[target]=value
                        else:manifest['compatibility'][target]=value
                        files['release.json']=json.dumps(manifest).encode()
                    self.edit_archive(path,malformed)
                    with self.assertRaises(GateError):self.gate()
                    path.write_bytes(original)

    def test_capability_mismatch_and_missing_negotiation_are_refused(self):
        for path, field in ((self.client, 'required_server_capabilities'), (self.server, 'server_capabilities')):
            original = path.read_bytes()
            for target, invalid in (('capabilities_version', None), ('capabilities_version', True),
                                    ('capabilities_version', 2), (field, True), (field, 3.0), (field, 1)):
                with self.subTest(component=path.name, field=target, value=invalid):
                    def mutate(files):
                        manifest = json.loads(files['release.json'])
                        manifest['compatibility'][target] = invalid
                        files['release.json'] = json.dumps(manifest).encode()
                    self.edit_archive(path, mutate)
                    with self.assertRaisesRegex(GateError, 'capability'): self.gate()
                    path.write_bytes(original)

    def test_declared_extra_credentials_and_duplicate_members_are_refused(self):
        original=self.client.read_bytes()
        def extra(files):
            files['server-auth.ini']=b'PRIVATE-CREDENTIAL-FIXTURE'
            manifest=json.loads(files['release.json'])
            manifest['files']['server-auth.ini']={'size':len(files['server-auth.ini']),
                                                'sha256':hashlib.sha256(files['server-auth.ini']).hexdigest()}
            files['release.json']=json.dumps(manifest).encode()
        self.edit_archive(self.client,extra)
        with self.assertRaisesRegex(GateError,'unexpected'):self.gate()
        self.client.write_bytes(original)
        with zipfile.ZipFile(self.client,'a') as archive:
            with self.assertWarns(UserWarning):archive.writestr('README.txt',b'duplicate')
        with self.assertRaisesRegex(GateError,'member set'):self.gate()

    def test_detached_signatures_use_only_explicit_temporary_public_key(self):
        key=self.root/'fixture-private.pem';public=self.root/'fixture-public.pem'
        subprocess.run(['openssl','genpkey','-algorithm','RSA','-pkeyopt','rsa_keygen_bits:2048','-out',str(key)],check=True,capture_output=True)
        subprocess.run(['openssl','pkey','-in',str(key),'-pubout','-out',str(public)],check=True,capture_output=True)
        client_sig=self.root/'client.sig';server_sig=self.root/'server.sig'
        for artifact,signature in ((self.client,client_sig),(self.server,server_sig)):
            subprocess.run(['openssl','dgst','-sha256','-sign',str(key),'-out',str(signature),str(artifact)],check=True,capture_output=True)
        self.assertTrue(self.gate(client_signature=client_sig,server_signature=server_sig,public_key=public)['detached_signatures_verified'])
        server_sig.write_bytes(b'bad-signature')
        with self.assertRaisesRegex(GateError,'signature verification'):self.gate(client_signature=client_sig,server_signature=server_sig,public_key=public)
        with self.assertRaisesRegex(GateError,'Both detached'):self.gate(public_key=public)

    def test_profile_package_has_canonical_services_and_no_player_capability(self):
        import runpy
        fixture=self.root/'profile-package'
        for name in ('tools/build_profile_package.py','tools/configure_server_profile.py',
                     'tools/profile_server.py','tools/economy_store.py','tools/economy_admin.py',
                     'tools/economy_client.py','server/__init__.py','server/services/__init__.py',
                     'server/services/profiles.py','server/services/economy.py','server/services/migrations.py',
                     'docs/server-economy.md','docs/server-profiles.md'):
            target=fixture/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(ROOT/name,target)
        (fixture/'build').mkdir();(fixture/'build/PlayFabGameSave.dll').write_bytes(b'fixture-provider')
        (fixture/'lan-room.json').write_text(json.dumps(dict(server='127.0.0.1',port=20067,room='1'*32,token='PRIVATE-CAPABILITY-DO-NOT-PACKAGE')))
        runpy.run_path(str(fixture/'tools/build_profile_package.py'),run_name='__main__')
        with zipfile.ZipFile(fixture/'build/fh6-server-profiles.zip') as archive:
            for name in ('profiles','economy','migrations'):
                self.assertIn('fh6-server-profiles/server/services/'+name+'.py',archive.namelist())
            self.assertNotIn(b'PRIVATE-CAPABILITY-DO-NOT-PACKAGE',b''.join(archive.read(name) for name in archive.namelist()))
