"""Real isolated standalone hosting lifecycle; never opens a game or user service."""
import configparser
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

from server import local_host
from server.protocol import pose_protocol as pose
from server.protocol import session_protocol as auxiliary
import run_launcher

ROOT=Path(__file__).resolve().parents[1]
ROOM='73'*16


class LocalHostingTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='fh6-local-host-test-')
        self.addCleanup(self.temp.cleanup)
        self.base=Path(self.temp.name)
        self.state=local_host.private_directory(self.base/'private-state')
        self.config=self.base/'server.ini'
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1',0));self.port=reservation.getsockname()[1]
        text=(ROOT/'server/server.example.ini').read_text().replace('port = 20067','port = '+str(self.port))
        self.config.write_text(text)
        self.secrets=self.base/'private.secrets.json'
        self.secrets.write_text(json.dumps(dict(schema=1,environment={'FH6MP_ROOM_KEY':ROOM})))
        self.secrets.chmod(0o600)
        self.addCleanup(self.stop)

    def stop(self):
        try:
            local_host.control(self.state,'stop')
            deadline=time.monotonic()+4
            while local_host.manager_running(self.state) and time.monotonic()<deadline:time.sleep(.02)
            self.assertFalse(local_host.manager_running(self.state))
        except local_host.HostingError as error:
            # Forged descriptors are restored inside the relevant test.
            self.fail(str(error))

    def invoke(self, operation, **kwargs):
        command=[sys.executable,str(ROOT/'server/local_host.py'),operation,'--config',str(self.config),'--secrets-file',str(self.secrets),'--state-dir',str(self.state)]
        command+=kwargs.pop('extra',[])
        completed=subprocess.run(command,capture_output=True,text=True,timeout=10,**kwargs)
        self.assertNotIn(ROOM,completed.stdout+completed.stderr)
        value=json.loads(completed.stdout.strip().splitlines()[-1])
        return completed,value

    def status_packet(self):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as query:
            query.settimeout(1);query.sendto(b'FH6STAT1'+b'q'*16,('127.0.0.1',self.port))
            return query.recvfrom(1025)[0]

    def wait_ready(self):
        deadline=time.monotonic()+4
        while time.monotonic()<deadline:
            try:
                if local_host.control(self.state,'status')['state']=='running':return
            except local_host.HostingError:pass
            time.sleep(.03)
        self.fail('owned synthetic server did not become ready')

    def test_check_result_is_read_only_and_does_not_echo_private_keys(self):
        path=self.base/'result.ini'
        completed,value=self.invoke('check',extra=['--result',str(path)])
        self.assertEqual(completed.returncode,0)
        self.assertEqual(value['state'],'valid')
        self.assertFalse((self.state/'control.json').exists())
        self.assertFalse((self.base/'data').exists())
        self.assertNotIn(ROOM,path.read_text())
        self.config.write_text(self.config.read_text().replace('capacity = 2','capacity = 200'))
        completed,value=self.invoke('check',extra=['--result',str(path)])
        self.assertEqual(completed.returncode,1)
        self.assertEqual(value['code'],'configuration_error')
        self.assertIn('message=',path.read_text())

    def test_detached_server_survives_controller_exit_and_client_departure(self):
        completed,value=self.invoke('start')
        self.assertEqual(completed.returncode,0,completed.stderr)
        self.assertEqual(value['state'],'running')
        self.assertEqual(self.status_packet()[:8],b'FH6INFO1')
        key=bytes.fromhex(ROOM)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            client.settimeout(1)
            first=pose.Pose(1,91,1,4222,(1.,100.,2.),pose.IDENTITY)
            client.sendto(pose.encode(first,key),('127.0.0.1',self.port))
            client.sendto(pose.encode(pose.Pose(1,91,2,4222,(1.,100.,2.),pose.IDENTITY,kind=pose.LEAVE),key),('127.0.0.1',self.port))
        self.assertEqual(local_host.control(self.state,'status')['state'],'running')
        self.assertEqual(json.loads(self.status_packet()[24:])['players'],0)
        completed,value=self.invoke('stop')
        self.assertEqual(completed.returncode,0)
        self.assertIn(value['state'],('stopping','stopped'))
        self.stop()
        self.assertIn('server_stopped',(self.state/'server.log').read_text())
        for filename in ('server.log','control.json','last-state.json'):
            path=self.state/filename
            if path.exists():self.assertNotIn(ROOM,path.read_text())

    def test_stop_notifies_connected_client_and_wrong_token_cannot_stop(self):
        self.assertEqual(self.invoke('start')[1]['state'],'running')
        info=local_host.descriptor(self.state)
        with socket.create_connection(('127.0.0.1',info['port']),timeout=1) as stranger:
            stranger.sendall(json.dumps(dict(schema=1,operation='stop',token='0'*64)).encode()+b'\n')
            self.assertEqual(json.loads(stranger.recv(2048))['code'],'control_refused')
        self.assertEqual(local_host.control(self.state,'status')['state'],'running')
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            client.settimeout(2)
            value=pose.Pose(2,92,1,4222,(1.,100.,2.),pose.IDENTITY)
            client.sendto(pose.encode(value,bytes.fromhex(ROOM)),('127.0.0.1',self.port))
            time.sleep(.05)
            self.assertEqual(self.invoke('stop')[0].returncode,0)
            self.assertEqual(auxiliary.decode(client.recvfrom(2048)[0],bytes.fromhex(ROOM)).kind,auxiliary.SERVER_STOP)

    def test_control_root_mismatch_is_refused_without_process_signals(self):
        self.assertEqual(self.invoke('start')[1]['state'],'running')
        original=local_host.descriptor(self.state)
        altered=dict(original,root='/different/server/installation')
        local_host.atomic_json(self.state/'control.json',altered)
        try:
            completed,value=self.invoke('stop')
            self.assertEqual(completed.returncode,1)
            self.assertEqual(value['code'],'control_refused')
            self.assertEqual(self.status_packet()[:8],b'FH6INFO1')
        finally:
            local_host.atomic_json(self.state/'control.json',original)

    @unittest.skipUnless(os.name!='nt','POSIX process-death injection for an owned synthetic daemon')
    def test_owned_daemon_crash_releases_lock_and_can_restart(self):
        output=(self.state/'crash-test.log').open('wb')
        process=subprocess.Popen([sys.executable,str(ROOT/'server/local_host.py'),'serve','--config',str(self.config),'--secrets-file',str(self.secrets),'--state-dir',str(self.state)],stdout=output,stderr=output,start_new_session=True)
        try:
            self.wait_ready()
            process.kill()  # Only this exact test-created server, never a PID lookup.
            process.wait(timeout=3)
            self.assertFalse(local_host.manager_running(self.state))
            self.assertEqual(self.invoke('start')[1]['state'],'running')
            self.assertEqual(self.status_packet()[:8],b'FH6INFO1')
        finally:
            if process.poll() is None:process.terminate();process.wait(timeout=3)
            output.close()

    @unittest.skipUnless(os.name!='nt','POSIX owned-process graceful signal check')
    def test_owned_daemon_sigterm_uses_normal_shutdown(self):
        with (self.state/'signal.log').open('wb') as output:
            process=subprocess.Popen([sys.executable,str(ROOT/'server/local_host.py'),'serve','--config',str(self.config),'--secrets-file',str(self.secrets),'--state-dir',str(self.state)],stdout=output,stderr=output,start_new_session=True)
        try:
            self.wait_ready();process.terminate()
            self.assertEqual(process.wait(timeout=3),0)
            self.assertFalse(local_host.manager_running(self.state))
            self.assertFalse((self.state/'control.json').exists())
            self.assertIn('server_stopped',(self.state/'signal.log').read_text())
        finally:
            if process.poll() is None:process.terminate();process.wait(timeout=3)

    def test_concurrent_start_returns_one_owned_server(self):
        command=[sys.executable,str(ROOT/'server/local_host.py'),'start','--config',str(self.config),'--secrets-file',str(self.secrets),'--state-dir',str(self.state)]
        processes=[subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) for _ in range(2)]
        outcomes=[]
        for process in processes:
            stdout,stderr=process.communicate(timeout=10)
            self.assertNotIn(ROOM,stdout+stderr)
            outcomes.append(json.loads(stdout.strip().splitlines()[-1]))
        self.assertTrue(any(item['state']=='running' for item in outcomes))
        self.assertTrue(all(item['state']=='running' or item['code']=='start_pending' for item in outcomes))
        self.assertEqual(self.status_packet()[:8],b'FH6INFO1')

    def test_linux_systemd_argv_is_fixed_and_has_no_private_values(self):
        with patch.object(local_host.subprocess,'run') as run,patch.object(local_host,'control',return_value=local_host.result('running')):
            run.return_value.returncode=0
            self.assertEqual(local_host.start(self.config,self.state,self.secrets,detach='systemd')['state'],'running')
        command=run.call_args.args[0]
        self.assertEqual(command[:4],['systemd-run','--user','--quiet','--collect'])
        self.assertNotIn(ROOM,' '.join(command))
        self.assertNotIn('shell',run.call_args.kwargs)
        self.assertIn('serve',command)

    @unittest.skipUnless(os.name!='nt','POSIX private-file permissions')
    def test_world_readable_secret_file_is_refused(self):
        self.secrets.chmod(0o644)
        self.assertEqual(self.invoke('check')[1]['code'],'configuration_error')


class LocalHostingBridgeTests(unittest.TestCase):
    def test_absolute_host_paths_and_literal_arguments(self):
        self.assertEqual(run_launcher.bridge_native_path('Z:\\tmp\\server config.ini'),Path('/tmp/server config.ini'))
        for path in ('C:\\Windows\\cmd.exe','relative.ini','Z:/tmp/x\nattack'):
            with self.assertRaises(ValueError):run_launcher.bridge_native_path(path)
        with tempfile.TemporaryDirectory() as temp:
            state=Path(temp);bridge=run_launcher.LocalServerBridge(state)
            config=state/'config;$(must-not-run).ini';config.write_text('dummy')
            request='[request]\nschema=1\noperation=check\ncontroller=\nconfig=Z:'+str(config)+'\nsecrets_file=\n'
            bridge.request.write_text(request)
            with patch.object(run_launcher.subprocess,'Popen') as launch:
                launch.return_value.poll.return_value=None
                bridge.poll()
            args=launch.call_args.args[0]
            self.assertIn(str(config),args)
            self.assertNotIn('shell',launch.call_args.kwargs)
            self.assertNotIn('--detach',args)
            if bridge.output:bridge.output.close()

    def test_invalid_bridge_request_has_bounded_redacted_result(self):
        with tempfile.TemporaryDirectory() as temp:
            bridge=run_launcher.LocalServerBridge(Path(temp))
            bridge.request.write_text('[request]\nschema=1\noperation=stop-everything\n')
            with patch.object(run_launcher.subprocess,'Popen') as launch:bridge.poll()
            launch.assert_not_called()
            parser=configparser.ConfigParser();parser.read(bridge.response)
            self.assertEqual(parser['result']['code'],'configuration_error')


@unittest.skipUnless(os.environ.get('FH6_RUN_NATIVE_LAUNCHER_TESTS')=='1','requires isolated native Proton fixture')
class NativeHostnameTests(unittest.TestCase):
    def test_real_resolver_and_cancellation_without_game_or_gui(self):
        proton=Path.home()/'.local/share/Steam/steamapps/common/Proton - Experimental/proton'
        with tempfile.TemporaryDirectory(prefix='fh6-native-hostname-') as temp:
            base=Path(temp);(base/'prefix').mkdir()
            obj=base/'fixture.obj';exe=base/'fixture.exe'
            subprocess.run(['clang','-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I'+str(ROOT/'src'),'--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin','-c',str(ROOT/'tests/test_local_hosting_hostname.c'),'-o',str(obj)],check=True,capture_output=True)
            stack=base/'stack.obj'
            subprocess.run(['clang','--target=x86_64-w64-windows-gnu','-c',str(ROOT/'src/launcher/launcher_stack.S'),'-o',str(stack)],check=True,capture_output=True)
            libraries=['kernel32','ucrtbase','ws2_32','user32']
            subprocess.run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:'+str(exe),str(obj),str(stack),*[f'/usr/lib/wine/x86_64-windows/lib{name}.a' for name in libraries]],check=True,capture_output=True)
            environment=dict(os.environ,STEAM_COMPAT_CLIENT_INSTALL_PATH=str(Path.home()/'.local/share/Steam'),STEAM_COMPAT_DATA_PATH=str(base/'prefix'),WINEDEBUG='-all',PROTON_USE_XALIA='0',FH6MP_HOSTNAME_REPORT='Z:'+str(base/'hostname-report.log').replace('/','\\'))
            completed=subprocess.run([str(proton),'run',str(exe)],env=environment,capture_output=True,text=True,timeout=60)
            self.assertEqual(completed.returncode,0,completed.stdout+completed.stderr)
            self.assertTrue((base/'hostname-report.log').exists(),completed.stdout+completed.stderr)
            self.assertIn('HOSTNAME_NATIVE_RESOLVE_CACHE_CANCEL_TIMEOUT_MODE_CLOSE_NO_AUTO_CONNECT=PASS',(base/'hostname-report.log').read_text())


if __name__=='__main__':unittest.main()
