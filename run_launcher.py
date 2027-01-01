#!/usr/bin/env python3
"""Linux desktop entry for the same portable launcher used on Windows."""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parent
DEFAULT_PROTON = Path.home()/'.local/share/Steam/steamapps/common/Proton - Experimental/proton'
DEFAULT_PREFIX = Path.home()/'.local/share/Steam/steamapps/compatdata/3750441605'
GAME_URI = 'steam://rungameid/16108024039066304512'


def prepare(fixture=False, local_build=False):
    # Immutable app directories let a future build coexist with an open launcher.
    gui = client = None
    manifest = ROOT/'build/launcher-updates/latest.ini'
    if not fixture and not local_build and manifest.is_file():
        release = configparser.ConfigParser()
        release.read(manifest)
        version = release['release']['version']
        if len(version) != 64 or any(ch not in '0123456789abcdef' for ch in version):
            raise RuntimeError('Invalid published launcher version')
        blobs = []
        for name in ('launcher-ui.exe', 'fh6-client.exe'):
            blob = (manifest.parent/'releases'/version/name).read_bytes()
            if len(blob) != int(release[name]['size']) or hashlib.sha256(blob).hexdigest() != release[name]['sha256']:
                raise RuntimeError('Published launcher integrity check failed: '+name)
            blobs.append(blob)
        hashes = [hashlib.sha256(blob).hexdigest() for blob in blobs]
        if hashlib.sha256(('FH6MP-release-1\n'+'\n'.join(hashes)).encode()).hexdigest() != version:
            raise RuntimeError('Published launcher version does not match its binaries')
        gui, client = blobs
    if gui is None:
        launcher = ROOT/'build/launcher-ui.exe'
        if fixture or (not local_build and not launcher.is_file()):
            launcher = ROOT/'build/ForzaMultiplayer.exe'
        gui = launcher.read_bytes()
        # Prefer production locally; keep fixture and pre-migration compatibility.
        helper = ROOT/'build/fh6-client.exe'
        if fixture or (not local_build and not helper.is_file()):
            helper = ROOT/'build/spawn_once.exe'
        client = helper.read_bytes()
    stamp = hashlib.sha256(gui+client).hexdigest()[:16]
    folder = ROOT/'build/launcher-runs'/stamp
    folder.mkdir(parents=True, exist_ok=True)
    for name, blob in (('ForzaMultiplayer.exe', gui), ('fh6-client.exe', client)):
        target = folder/name
        if target.exists():
            if target.read_bytes() != blob:
                raise RuntimeError(f'Unexpected launcher image: {target}')
        else:
            target.write_bytes(blob)
    hashes=[hashlib.sha256(blob).hexdigest() for blob in (gui,client)]
    release=hashlib.sha256(('FH6MP-release-1\n'+'\n'.join(hashes)).encode()).hexdigest()
    (folder/'release-id').write_text(release+'\n')
    # Settings/logs survive application updates.
    state = ROOT/('launcher-state-fixture' if fixture else 'launcher-state')
    state.mkdir(exist_ok=True)
    (state/'logs').mkdir(exist_ok=True)
    config = state/'launcher.ini'
    if not config.exists():
        room_path = ROOT/'lan-room.json'
        room = json.loads(room_path.read_text()) if room_path.is_file() else {'server': '127.0.0.1', 'port': 20067, 'room': ''}
        with config.open('x') as output:
            output.write('[launcher]\nserver='+room['server']+'\nport='+str(room['port'])+'\nroom='+room['room']+'\ngame=\n')
        config.chmod(0o600)
    return folder, state


def image_matches(command, name, folder=None):
    normalized = command.strip('"').replace('\\', '/').casefold()
    if normalized.rsplit('/', 1)[-1] != name.casefold():
        return False
    root = folder or ROOT/'build/launcher-runs'
    expected = ('Z:' + str(root)).replace('\\', '/').casefold().rstrip('/')+'/'
    return normalized.startswith(expected)


def owned_images(name, folder=None, fixture=False):
    for process in Path('/proc').iterdir():
        if not process.name.isdecimal():
            continue
        try:
            args = (process/'cmdline').read_bytes().decode(errors='replace').split('\0')
            if not image_matches(args[0], name, folder):
                continue
            if name == 'ForzaMultiplayer.exe':
                if '--worker-fixture' in args or ('--fixture-ui' in args) != fixture:
                    continue
            yield int(process.name)
        except OSError:
            pass


def owned_helpers(folder=None, fixture=False):
    if fixture:
        for process in Path('/proc').iterdir():
            if not process.name.isdecimal():
                continue
            try:
                args = (process/'cmdline').read_bytes().decode(errors='replace').split('\0')
                if image_matches(args[0], 'ForzaMultiplayer.exe', folder) and '--worker-fixture' in args:
                    yield int(process.name)
            except OSError:
                pass
    else:
        yield from owned_images('fh6-client.exe', folder)


def service_action(active, gui_alive, helper_alive, age, launch_pending=False):
    if not active:
        return 'start'
    if gui_alive:
        return 'activate'
    if helper_alive:
        return 'cleanup'
    return 'starting' if launch_pending or age < 20 else 'restart'


def prefix_processes(prefix, process_root=Path('/proc')):
    """Inspect only commands belonging to this exact game prefix."""
    prefix=str(Path(prefix).resolve())
    for process in process_root.iterdir():
        if not process.name.isdecimal():
            continue
        try:
            args=(process/'cmdline').read_bytes().decode(errors='replace').split('\0')
            if not game_process(args) and not wineserver_wait(args) and not ('waitforexitandrun' in args and str(ROOT.parent/'Forza Horizon 6/game/forzahorizon6_loader.exe') in args):
                continue
            environment=dict(item.split('=',1) for item in (process/'environ').read_bytes().decode(errors='replace').split('\0') if '=' in item)
            if environment.get('STEAM_COMPAT_DATA_PATH')==prefix or environment.get('WINEPREFIX')==str(Path(prefix)/'pfx'):
                yield args
        except (OSError,ValueError):
            continue


def game_process(args):
    return bool(args and args[0].replace('\\','/').rsplit('/',1)[-1].casefold()=='forzahorizon6.exe')


def game_alive(prefix):
    return any(game_process(args) for args in prefix_processes(prefix))


def wineserver_wait(args):
    return len(args)>=2 and Path(args[0]).name=='wineserver' and args[1]=='-w'


def launch_waiting(commands):
    target=str(ROOT.parent/'Forza Horizon 6/game/forzahorizon6_loader.exe')
    return any('waitforexitandrun' in args and target in args for args in commands) and any(wineserver_wait(args) for args in commands)


def steam_launch_pending(prefix):
    # The Proton parent keeps its verb for the game's whole lifetime. Require
    # the actual pre-launch wineserver waiter to distinguish closing the game
    # normally from a newly queued Steam launch.
    return launch_waiting(list(prefix_processes(prefix)))


def handoff_allowed(gui, helper, running, requested, pending):
    return gui and not helper and not running and (requested or pending)


def pending_marker(state):
    marker=state/'game-launch.pending'
    try:
        return time.time()-marker.stat().st_mtime<150
    except OSError:
        return False


def await_game(prefix,state):
    marker=state/'game-launch.pending';marker.touch()
    try:
        deadline=time.monotonic()+120
        while time.monotonic()<deadline:
            if game_alive(prefix):
                return True
            time.sleep(.25)
        subprocess.Popen(['kdialog','--error','Forza did not start within 120 seconds. The multiplayer launcher stayed closed to avoid blocking Steam. Try Play in Steam again.'])
        return False
    finally:
        marker.unlink(missing_ok=True)


def launcher_startup(folder, proton, prefix, state, launched_after):
    """Only an explicit launcher Start game request creates this short-lived mode.
    A direct Steam launch (including a prefix handoff) never calls this function.
    """
    logs=Path(state)/'logs';logs.mkdir(parents=True,exist_ok=True)
    ticket=int(launched_after*10_000_000)+116444736000000000
    path=logs/('startup-'+time.strftime('%Y%m%d-%H%M%S')+'.log')
    env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
         'STEAM_COMPAT_DATA_PATH':str(prefix),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
    with path.open('wb') as output:
        path.chmod(0o600)
        try:
            result=subprocess.run([str(proton),'runinprefix',str(Path(folder)/'fh6-client.exe'),
                                   '--startup',str(ticket)],env=env,cwd=folder,
                                  stdout=output,stderr=subprocess.STDOUT,timeout=125)
            return result.returncode
        except (OSError,subprocess.TimeoutExpired):
            return 1


def state_directory(fixture=False):
    return ROOT/('launcher-state-fixture' if fixture else 'launcher-state')


def bridge_native_path(value):
    """Accept only Wine Z: absolute paths, never a shell command or arbitrary drive."""
    if not isinstance(value, str) or len(value)>2048 or any(ord(ch)<32 for ch in value):
        raise ValueError('invalid local server path')
    normalized=value.replace('\\','/')
    if not normalized.startswith(('Z:/','z:/')):
        raise ValueError('local server path must use the host filesystem')
    return Path(normalized[2:]).resolve()


class LocalServerBridge:
    """Execute explicit GUI requests; the server's separate user unit outlives us."""
    def __init__(self, state):
        self.state=Path(state)
        self.request=self.state/'local-server.request'
        self.response=self.state/'local-server.response'
        self.process=None
        self.output=None
        self.deadline=0.

    def poll(self):
        if self.process is not None:
            if self.process.poll() is None:
                return
            self.process=None
            if self.output:self.output.close();self.output=None
            if not self.response.exists():
                self.failure('start_failed')
        if not self.request.exists():return
        processing=self.request.with_suffix('.processing')
        try:
            self.request.replace(processing)
            with processing.open('rb') as stream:raw=stream.read(22001)
            if len(raw)>22000:raise ValueError('oversized request')
            parser=configparser.ConfigParser(interpolation=None,strict=True)
            parser.read_string(raw.decode('utf-8'))
            if parser.defaults() or parser.sections()!=['request'] or set(parser['request'])!={'schema','operation','controller','config','secrets_file'}:
                raise ValueError('invalid local server request')
            value=parser['request']
            if value['schema']!='1' or value['operation'] not in ('start','stop','status','check'):
                raise ValueError('invalid local server operation')
            controller=bridge_native_path(value['controller']) if value['controller'] else ROOT/'server/local_host.py'
            if controller.name!='local_host.py' or not controller.is_file():
                raise ValueError('select server/local_host.py')
            command=[sys.executable,str(controller),value['operation'],'--state-dir',str(self.state/'local-server'),'--result',str(self.response)]
            if value['config']:command+=['--config',str(bridge_native_path(value['config']))]
            if value['secrets_file']:command+=['--secrets-file',str(bridge_native_path(value['secrets_file']))]
            if value['operation']=='start':command+=['--detach','systemd']
            self.response.unlink(missing_ok=True)
            private=self.state/'local-server';private.mkdir(mode=0o700,exist_ok=True)
            self.output=(private/'controller.log').open('ab')
            self.process=subprocess.Popen(command,stdin=subprocess.DEVNULL,stdout=self.output,stderr=self.output,close_fds=True)
        except (OSError,ValueError,UnicodeError,configparser.Error):
            if self.output:self.output.close();self.output=None
            self.failure('configuration_error')
        finally:
            processing.unlink(missing_ok=True)

    def failure(self, code):
        from server.local_host import result,write_result
        write_result(self.response,result(code,'error'))

    def finish_pending(self):
        # Finish an already-clicked control request before this launcher service
        # exits. A running server is never stopped here.
        deadline=time.monotonic()+7
        self.poll()
        while self.process is not None and time.monotonic()<deadline:
            time.sleep(.05)
            self.poll()
        if self.output:self.output.close();self.output=None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--foreground', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--fixture-ui', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--local-build', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--proton', type=Path, default=DEFAULT_PROTON)
    parser.add_argument('--prefix', type=Path, default=DEFAULT_PREFIX)
    args = parser.parse_args()
    if not args.foreground:
        unit = 'fh6-launcher-test' if args.fixture_ui else 'fh6-launcher'
        active = subprocess.run(['systemctl','--user','is-active','--quiet',unit]).returncode == 0
        age = 0.
        if active:
            value = subprocess.check_output(['systemctl','--user','show',unit,'--property=ActiveEnterTimestampMonotonic','--value'], text=True).strip()
            age = time.monotonic()-int(value or '0')/1_000_000
        action = service_action(active, any(owned_images('ForzaMultiplayer.exe', fixture=args.fixture_ui)),
                                any(owned_helpers(fixture=args.fixture_ui)), age, pending_marker(state_directory(args.fixture_ui)))
        if action in ('activate','starting'):
            state = state_directory(args.fixture_ui)
            state.mkdir(exist_ok=True)
            (state/'show-launcher.request').touch()
            return 0
        if action == 'cleanup':
            subprocess.Popen(['kdialog','--msgbox','The previous multiplayer helper is still cleaning up. Wait for it to finish, or press F7 in the game.'])
            return 0
        if action == 'restart':
            # A stale Proton start.exe can outlive the GUI after a game restart.
            # Recheck ownership immediately before stopping only this scope.
            if any(owned_images('ForzaMultiplayer.exe', fixture=args.fixture_ui)) or any(owned_helpers(fixture=args.fixture_ui)):
                return 0
            subprocess.run(['systemctl','--user','stop',unit],check=True)
        command = ['systemd-run','--user',f'--unit={unit}','--collect',f'--working-directory={ROOT.parent}/Forza Horizon 6']
        for key in ('DISPLAY','WAYLAND_DISPLAY','XAUTHORITY','XDG_RUNTIME_DIR','DBUS_SESSION_BUS_ADDRESS'):
            if key in os.environ:
                command.append(f'--setenv={key}={os.environ[key]}')
        forwarded = ['--foreground','--proton',str(args.proton.expanduser().resolve()),'--prefix',str(args.prefix.expanduser().resolve())]
        if args.fixture_ui:
            forwarded.append('--fixture-ui')
        if args.local_build:
            forwarded.append('--local-build')
        subprocess.run([*command,sys.executable,str(Path(__file__).resolve()),*forwarded],check=True)
        return 0
    if not args.proton.is_file() or not args.prefix.is_dir():
        raise RuntimeError('Configured Proton installation or game prefix missing')
    folder, state = prepare(args.fixture_ui, local_build=args.local_build)
    request = state/('start-game-fixture.request' if args.fixture_ui else 'start-game.request')
    request.unlink(missing_ok=True)
    reload_request=state/'launcher-reload.request'
    reload_request.unlink(missing_ok=True)
    local_server_bridge=LocalServerBridge(state)
    env = {**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
           'STEAM_COMPAT_DATA_PATH':str(args.prefix),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all',
           'FH6MP_RELOAD_REQUEST':'Z:'+str(reload_request).replace('/','\\'),
           'FH6MP_LOCAL_SERVER_BRIDGE':'Z:'+str(local_server_bridge.request).replace('/','\\'),
           'FH6MP_LOCAL_SERVER_RESULT':'Z:'+str(local_server_bridge.response).replace('/','\\'),
           'FH6MP_GAME_REQUEST':'Z:'+str(request).replace('/','\\'),
           'FH6MP_CONFIG_PATH':'Z:'+str(state/'launcher.ini').replace('/','\\'),
           'FH6MP_LOG_PATH':'Z:'+str(state/'logs').replace('/','\\')}
    command = [str(args.proton),'runinprefix',str(folder/'ForzaMultiplayer.exe')]
    if args.fixture_ui:
        command.append('--fixture-ui')
    show_request = state/'show-launcher.request'
    # Steam's waitforexitandrun waits for ALL processes in this prefix. Never
    # introduce the GUI into a prefix whose Steam launch is already waiting.
    if not args.fixture_ui and not game_alive(args.prefix) and steam_launch_pending(args.prefix):
        if not await_game(args.prefix,state):
            return 0
    resume_background = False
    while True:
        release_marker=folder/'release-id'
        if release_marker.is_file():env['FH6MP_RELEASE']=release_marker.read_text().strip()
        else:env.pop('FH6MP_RELEASE',None)
        gui_command = [*command, '--background'] if resume_background else command
        process = subprocess.Popen(gui_command,env=env,cwd=folder)
        resume_background = False
        gui_seen = False
        started = time.monotonic()
        activators = []
        handoff = False
        startup_requested = False
        launched_after = 0.
        while process.poll() is None:
            local_server_bridge.poll()
            gui_alive = any(owned_images('ForzaMultiplayer.exe', folder, args.fixture_ui))
            gui_seen = gui_seen or gui_alive
            if not gui_alive and (gui_seen or time.monotonic()-started > 30):
                break
            if show_request.exists() and gui_alive:
                show_request.unlink(missing_ok=True)
                activators.append(subprocess.Popen([*command,'--activate'],env=env,cwd=folder))
            activators = [p for p in activators if p.poll() is None]
            requested=request.exists()
            if args.fixture_ui:
                if requested:request.unlink(missing_ok=True)
            elif handoff_allowed(gui_alive,any(owned_helpers(folder)),game_alive(args.prefix),requested,steam_launch_pending(args.prefix)):
                # The native handler rechecks its child handle atomically on the
                # UI thread. A concurrent Connect/Check refuses the handoff.
                marker=state/'game-launch.pending';marker.touch()
                try:
                    result=subprocess.run([*command,'--yield-for-game'],env=env,cwd=folder,timeout=10)
                except (OSError,subprocess.TimeoutExpired) as error:
                    print(f'Launcher handoff failed: {error}',file=sys.stderr)
                    result=None
                if result is not None and result.returncode==0:
                    request.unlink(missing_ok=True)
                    if requested:
                        startup_requested=True;launched_after=time.time()
                        subprocess.Popen(['steam',GAME_URI],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                    handoff=True
                    break
                marker.unlink(missing_ok=True)
            elif requested and game_alive(args.prefix):
                request.unlink(missing_ok=True)
            time.sleep(.2)
        local_server_bridge.finish_pending()
        # A GUI crash must not end the systemd scope while a native owner remains.
        # Never terminate a helper or a shared wineserver to release Steam.
        while any(owned_helpers(folder,args.fixture_ui)):
            time.sleep(.5)
        if handoff:
            if await_game(args.prefix,state):
                if startup_requested:
                    launcher_startup(folder,args.proton,args.prefix,state,launched_after)
                resume_background = True
                continue  # Reopen the same immutable GUI after the game exists.
            return 0
        if reload_request.exists():
            reload_request.unlink(missing_ok=True)
            folder,state=prepare(args.fixture_ui, local_build=args.local_build)
            command=[str(args.proton),'runinprefix',str(folder/'ForzaMultiplayer.exe')]
            if args.fixture_ui:command.append('--fixture-ui')
            continue
        request.unlink(missing_ok=True)
        return process.poll() or 0


if __name__ == '__main__':
    raise SystemExit(main())
