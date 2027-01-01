"""Owner-local launcher control for the same standalone server runtime.

No PID is signalled. A detached process exposes only status/stop through a
loopback socket protected by a random capability in an owner-private directory.
"""
import argparse
from contextlib import contextmanager
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

MESSAGES = {
    'running': 'Standalone server is running independently of the launcher.',
    'stopped': 'Standalone server is stopped.',
    'stopping': 'Graceful server shutdown requested. Players will disconnect.',
    'valid': 'Server configuration and private key inputs are valid.',
    'configuration_error': 'Server configuration or private key inputs are invalid. Check the server log.',
    'start_failed': 'Server could not start. Check its address, port, data permissions and server log.',
    'start_timeout': 'Server startup has not completed. Check the server log before retrying.',
    'start_pending': 'Another local server operation is still in progress. Check status before retrying.',
    'already_running': 'A server is already running. Stop it before starting a different configuration.',
    'control_unavailable': 'The local server controller is unavailable. No process was stopped.',
    'control_refused': 'Local server ownership could not be verified. No process was stopped.',
    'private_state': 'Local server control state must be in an owner-private directory.',
    'secrets_required': 'Linux independent hosting requires a selected private server secrets JSON file.',
    'systemd_unavailable': 'Independent Linux hosting could not start. Check the user service manager and server log.',
}


class HostingError(ValueError):
    def __init__(self, code, field=None):
        self.code = code
        self.field = field
        super().__init__(MESSAGES[code])


def result(code, state=None):
    return dict(schema=1, state=state or code, code=code, message=MESSAGES[code])


def windows_private_acl(path, *, secure=False):
    """Verify current-user ownership; protect only our own runtime directory.

    Config/secret files are inspected, never permission-modified. Administrators
    and SYSTEM may inspect secret files, as they already control the machine.
    """
    import ctypes
    from ctypes import wintypes as w
    advapi=ctypes.WinDLL('advapi32',use_last_error=True)
    kernel=ctypes.WinDLL('kernel32',use_last_error=True)
    pointer=ctypes.c_void_p
    advapi.OpenProcessToken.argtypes=[w.HANDLE,w.DWORD,ctypes.POINTER(w.HANDLE)]
    advapi.GetTokenInformation.argtypes=[w.HANDLE,ctypes.c_int,pointer,w.DWORD,ctypes.POINTER(w.DWORD)]
    advapi.GetNamedSecurityInfoW.argtypes=[w.LPWSTR,ctypes.c_int,w.DWORD,ctypes.POINTER(pointer),pointer,ctypes.POINTER(pointer),pointer,ctypes.POINTER(pointer)]
    advapi.GetNamedSecurityInfoW.restype=w.DWORD
    advapi.EqualSid.argtypes=[pointer,pointer]
    advapi.ConvertSidToStringSidW.argtypes=[pointer,ctypes.POINTER(w.LPWSTR)]
    advapi.ConvertStringSecurityDescriptorToSecurityDescriptorW.argtypes=[w.LPCWSTR,w.DWORD,ctypes.POINTER(pointer),pointer]
    advapi.GetSecurityDescriptorDacl.argtypes=[pointer,ctypes.POINTER(w.BOOL),ctypes.POINTER(pointer),ctypes.POINTER(w.BOOL)]
    advapi.SetNamedSecurityInfoW.argtypes=[w.LPWSTR,ctypes.c_int,w.DWORD,pointer,pointer,pointer,pointer]
    advapi.SetNamedSecurityInfoW.restype=w.DWORD
    advapi.GetAclInformation.argtypes=[pointer,pointer,w.DWORD,ctypes.c_int]
    advapi.GetAce.argtypes=[pointer,w.DWORD,ctypes.POINTER(pointer)]
    kernel.GetCurrentProcess.restype=w.HANDLE
    kernel.LocalFree.argtypes=[pointer]
    kernel.LocalFree.restype=pointer
    kernel.CloseHandle.argtypes=[w.HANDLE]
    token=w.HANDLE();descriptor=pointer();protected=pointer();sid_text=w.LPWSTR()
    try:
        if not advapi.OpenProcessToken(kernel.GetCurrentProcess(),8,ctypes.byref(token)):raise OSError()
        size=w.DWORD();advapi.GetTokenInformation(token,1,None,0,ctypes.byref(size))
        buffer=ctypes.create_string_buffer(size.value)
        if not advapi.GetTokenInformation(token,1,buffer,size,ctypes.byref(size)):raise OSError()
        current=pointer.from_buffer(buffer)
        owner=pointer();dacl=pointer()
        if advapi.GetNamedSecurityInfoW(str(path),1,5,ctypes.byref(owner),None,ctypes.byref(dacl),None,ctypes.byref(descriptor)):raise OSError()
        if not advapi.EqualSid(owner,current):raise OSError()
        if not advapi.ConvertSidToStringSidW(current,ctypes.byref(sid_text)):raise OSError()
        current_text=sid_text.value
        if secure:
            sddl='D:P(A;OICI;FA;;;'+current_text+')(A;OICI;FA;;;SY)'
            if not advapi.ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl,1,ctypes.byref(protected),None):raise OSError()
            present=w.BOOL();defaulted=w.BOOL();acl=pointer()
            if not advapi.GetSecurityDescriptorDacl(protected,ctypes.byref(present),ctypes.byref(acl),ctypes.byref(defaulted)) or not present.value:raise OSError()
            if advapi.SetNamedSecurityInfoW(str(path),1,0x80000004,None,None,acl,None):raise OSError()
        else:
            if not dacl:raise OSError()
            class AclSize(ctypes.Structure):
                _fields_=[('count',w.DWORD),('used',w.DWORD),('free',w.DWORD)]
            details=AclSize()
            if not advapi.GetAclInformation(dacl,ctypes.byref(details),ctypes.sizeof(details),2):raise OSError()
            for index in range(details.count):
                ace=pointer()
                if not advapi.GetAce(dacl,index,ctypes.byref(ace)):raise OSError()
                kind=ctypes.c_ubyte.from_address(ace.value).value
                if kind==1:continue  # Deny ACEs cannot disclose a secret.
                if kind!=0:raise OSError()  # Complex ACLs fail closed.
                text=w.LPWSTR()
                try:
                    if not advapi.ConvertSidToStringSidW(pointer(ace.value+8),ctypes.byref(text)):raise OSError()
                    if text.value not in (current_text,'S-1-5-18','S-1-5-32-544'):raise OSError()
                finally:
                    if text:kernel.LocalFree(ctypes.cast(text,pointer))
    except (OSError,ValueError,TypeError) as error:
        raise HostingError('private_state') from error
    finally:
        if sid_text:kernel.LocalFree(ctypes.cast(sid_text,pointer))
        if protected:kernel.LocalFree(protected)
        if descriptor:kernel.LocalFree(descriptor)
        if token:kernel.CloseHandle(token)


def private_directory(path):
    path = Path(path).expanduser().absolute()
    if path.is_symlink():
        raise HostingError('private_state')
    path.mkdir(parents=True, mode=0o700, exist_ok=True)
    details = path.stat()
    if os.name=='nt':
        if getattr(path.lstat(),'st_file_attributes',0)&0x400:raise HostingError('private_state')
        windows_private_acl(path,secure=True)
        for name in ('control.json','manager.lock','launch.lock'):
            item=path/name
            if item.exists():
                if item.is_symlink() or getattr(item.lstat(),'st_file_attributes',0)&0x400:raise HostingError('private_state')
                windows_private_acl(item,secure=True)
    if os.name != 'nt' and (details.st_uid != os.getuid() or stat.S_IMODE(details.st_mode) & 0o077):
        raise HostingError('private_state')
    return path.resolve()


@contextmanager
def file_lock(path):
    """Kernel-released ownership, including abrupt death and machine restart."""
    flags=os.O_RDWR|os.O_CREAT
    if hasattr(os,'O_NOFOLLOW'):flags|=os.O_NOFOLLOW
    fd=os.open(path,flags,0o600)
    locked=False
    try:
        if os.name=='nt':
            import msvcrt
            if os.fstat(fd).st_size==0:os.write(fd,b'0')
            os.lseek(fd,0,0)
            try:msvcrt.locking(fd,msvcrt.LK_NBLCK,1)
            except OSError as error:raise HostingError('start_pending') from error
        else:
            import fcntl
            try:fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError as error:raise HostingError('start_pending') from error
        locked=True
        yield
    finally:
        if locked:
            if os.name=='nt':
                import msvcrt
                os.lseek(fd,0,0);msvcrt.locking(fd,msvcrt.LK_UNLCK,1)
            else:
                import fcntl
                fcntl.flock(fd,fcntl.LOCK_UN)
        os.close(fd)


def manager_running(state):
    try:
        with file_lock(state/'manager.lock'):return False
    except HostingError as error:
        if error.code=='start_pending':return True
        raise


def atomic_json(path, value):
    path = Path(path)
    fd, temporary = tempfile.mkstemp(prefix='.local-host-', dir=path.parent)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as output:
            json.dump(value, output, separators=(',', ':'))
            output.write('\n')
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def read_private_json(path, maximum=65536):
    path = Path(path)
    if path.is_symlink():
        raise HostingError('private_state')
    try:
        details = path.stat()
        if os.name=='nt':windows_private_acl(path)
        if os.name != 'nt' and (details.st_uid != os.getuid() or stat.S_IMODE(details.st_mode) & 0o077):
            raise HostingError('private_state')
        with path.open('rb') as stream:
            raw = stream.read(maximum+1)
        if len(raw)>maximum:
            raise ValueError()
        def unique(pairs):
            value = {}
            for key, item in pairs:
                if key in value:
                    raise ValueError()
                value[key] = item
            return value
        return json.loads(raw, object_pairs_hook=unique)
    except HostingError:
        raise
    except (OSError, ValueError, UnicodeError, RecursionError) as error:
        raise HostingError('control_refused') from error


def load_settings(filename, secrets_file=None):
    from server.config import ConfigError, load_config, SCHEMA
    environment = dict(os.environ)
    overrides = {}
    if secrets_file:
        try:
            value = read_private_json(secrets_file)
            if type(value) is not dict or set(value)!={'schema','environment'} or value['schema']!=1 or type(value['environment']) is not dict or len(value['environment'])>256:
                raise ValueError()
            for key, item in value['environment'].items():
                if type(key) is not str or not re.fullmatch('[A-Za-z_][A-Za-z_0-9]{0,127}',key) or type(item) is not str or not re.fullmatch('[a-fA-F0-9]{32}|[a-fA-F0-9]{64}',item):
                    raise ValueError()
                overrides[key] = item
            environment.update(overrides)
        except (ValueError, HostingError) as error:
            raise HostingError('configuration_error','private_server_secrets') from error
    try:
        return load_config(filename, environ=environment), overrides
    except (ConfigError, OSError, ValueError) as error:
        # Report only known schema field names; never echo arbitrary configured
        # values, unknown field names, paths, or secret contents.
        candidate=str(error).split(':',1)[0]
        known={section+'.'+key for section,keys in SCHEMA.items() for key in keys}
        raise HostingError('configuration_error',candidate if candidate in known else 'server_configuration') from error


def descriptor(state):
    path = state/'control.json'
    if not path.exists():
        return None
    value = read_private_json(path, 4096)
    if type(value) is not dict or set(value)!={'schema','root','config','port','token'} or value['schema']!=1 or value['root']!=str(ROOT) or type(value['config']) is not str or type(value['port']) is not int or not 1<=value['port']<=65535 or type(value['token']) is not str or not re.fullmatch('[a-f0-9]{64}',value['token']):
        raise HostingError('control_refused')
    return value


def control(state, operation):
    info = descriptor(state)
    if info is None or not manager_running(state):
        return result('stopped')
    request = json.dumps(dict(schema=1, token=info['token'], operation=operation),separators=(',',':')).encode()+b'\n'
    try:
        with socket.create_connection(('127.0.0.1',info['port']),timeout=.7) as connection:
            connection.settimeout(.7)
            connection.sendall(request)
            raw = b''
            while b'\n' not in raw and len(raw)<=1024:
                chunk = connection.recv(min(1025-len(raw),1025))
                if not chunk:
                    break
                raw += chunk
        value = json.loads(raw)
        if type(value) is not dict or value.get('schema')!=1 or value.get('code') not in MESSAGES or set(value)!={'schema','state','code','message'} or value['message']!=MESSAGES[value['code']]:
            raise ValueError()
        return value
    except (OSError, ValueError, UnicodeError) as error:
        raise HostingError('control_unavailable') from error


def serve(config_file, state, secrets_file=None):
    from server.runtime import run
    config, environment = load_settings(config_file,secrets_file)
    # Only this detached process receives explicit server secrets. The launcher
    # and its client credential environment are never modified.
    os.environ.update(environment)
    stop = threading.Event()
    errors = []
    def runner():
        try:
            run(config,stop)
        except Exception:
            errors.append(True)
            print(json.dumps(dict(event='local_server_runtime_failed',message=MESSAGES['start_failed'])),flush=True)
    ownership=file_lock(state/'manager.lock')
    try:ownership.__enter__()
    except HostingError:return 3
    for name in ('SIGINT','SIGTERM','SIGBREAK'):
        if hasattr(signal,name):signal.signal(getattr(signal,name),lambda signum,frame:stop.set())
    token = secrets.token_hex(32)
    thread = threading.Thread(target=runner)
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_STREAM) as listener:
            listener.bind(('127.0.0.1',0));listener.listen(4);listener.settimeout(.1)
            thread.start()
            time.sleep(.15)
            if not thread.is_alive():
                atomic_json(state/'last-state.json',result('start_failed','error'))
                return 1
            atomic_json(state/'control.json',dict(schema=1,root=str(ROOT),config=str(Path(config_file).resolve()),port=listener.getsockname()[1],token=token))
            atomic_json(state/'last-state.json',result('running'))
            while thread.is_alive():
                try:
                    connection,_ = listener.accept()
                except socket.timeout:
                    continue
                with connection:
                    connection.settimeout(.4)
                    try:
                        raw=b''
                        while b'\n' not in raw and len(raw)<=512:
                            chunk=connection.recv(min(513-len(raw),513))
                            if not chunk:break
                            raw+=chunk
                        request=json.loads(raw)
                        allowed=type(request) is dict and set(request)=={'schema','token','operation'} and request['schema']==1 and type(request['token']) is str and hmac.compare_digest(request['token'],token) and request['operation'] in ('status','stop')
                        if not allowed:
                            reply=result('control_refused','error')
                        elif request['operation']=='stop':
                            stop.set();reply=result('stopping')
                        else:
                            reply=result('stopping' if stop.is_set() else 'running')
                        connection.sendall(json.dumps(reply,separators=(',',':')).encode()+b'\n')
                    except (OSError,ValueError,UnicodeError,TypeError):
                        pass
            thread.join()
            atomic_json(state/'last-state.json',result('start_failed','error') if errors else result('stopped'))
            return 1 if errors else 0
    finally:
        stop.set()
        if thread.is_alive():thread.join()
        # Only this owner removes its own capability and lock.
        (state/'control.json').unlink(missing_ok=True)
        ownership.__exit__(None,None,None)


def start(config_file, state, secrets_file=None, detach='process'):
    with file_lock(state/'launch.lock'):
        return start_locked(config_file,state,secrets_file,detach)


def start_locked(config_file, state, secrets_file=None, detach='process'):
    config,_ = load_settings(config_file,secrets_file)
    if not manager_running(state):
        # A released OS lock proves no server manager owns this state. Do not
        # contact or signal any process from a stale descriptor.
        (state/'control.json').unlink(missing_ok=True)
    existing=descriptor(state)
    if existing is not None:
        current=control(state,'status')
        if current['state'] in ('running','stopping'):
            return current if existing['config']==str(config.path) else result('already_running','error')
    if manager_running(state):
        raise HostingError('start_pending')
    command=[sys.executable,str(Path(__file__).resolve()),'serve','--config',str(config.path),'--state-dir',str(state)]
    if secrets_file:command+=['--secrets-file',str(Path(secrets_file).resolve())]
    (state/'last-state.json').unlink(missing_ok=True)
    log=state/'server.log'
    if detach=='systemd':
        if not secrets_file:
            raise HostingError('secrets_required')
        unit='fh6-local-server-'+hashlib.sha256(str(state).encode()).hexdigest()[:16]
        command=['systemd-run','--user','--quiet','--collect','--unit='+unit,'--property=StandardOutput=append:'+str(log),'--property=StandardError=append:'+str(log),*command]
        try:
            completed=subprocess.run(command,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=5)
        except (OSError,subprocess.TimeoutExpired) as error:
            raise HostingError('systemd_unavailable') from error
        if completed.returncode:
            raise HostingError('systemd_unavailable')
    else:
        with log.open('ab',buffering=0) as output:
            options=dict(stdin=subprocess.DEVNULL,stdout=output,stderr=output,cwd=ROOT,close_fds=True)
            if os.name=='nt':options['creationflags']=subprocess.DETACHED_PROCESS|subprocess.CREATE_NEW_PROCESS_GROUP
            else:options['start_new_session']=True
            subprocess.Popen(command,**options)
    deadline=time.monotonic()+5
    while time.monotonic()<deadline:
        try:
            current=control(state,'status')
            if current['state']=='running':return current
        except HostingError as error:
            if error.code not in ('control_unavailable',):raise
        failed=state/'last-state.json'
        if failed.exists() and not manager_running(state):
            value=read_private_json(failed,2048)
            if value.get('state')=='error':return value
        time.sleep(.05)
    return result('start_timeout','error')


def write_result(path, value):
    if not path:return
    path=Path(path);path.parent.mkdir(parents=True,exist_ok=True)
    fd,temporary=tempfile.mkstemp(prefix='.result-',dir=path.parent)
    try:
        with os.fdopen(fd,'w',encoding='ascii',newline='\n') as stream:
            stream.write('[result]\n')
            for key in ('schema','state','code','message'):stream.write(key+'='+str(value[key])+'\n')
        os.replace(temporary,path)
    finally:Path(temporary).unlink(missing_ok=True)


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation',choices=('start','stop','status','check','serve'))
    parser.add_argument('--config',type=Path)
    parser.add_argument('--secrets-file',type=Path)
    parser.add_argument('--state-dir',type=Path,required=True)
    parser.add_argument('--result',type=Path)
    parser.add_argument('--detach',choices=('process','systemd'),default='process')
    args=parser.parse_args(argv)
    try:
        state=private_directory(args.state_dir)
        if args.operation in ('start','check','serve') and not args.config:
            raise HostingError('configuration_error')
        if args.operation=='serve':return serve(args.config,state,args.secrets_file)
        if args.operation=='start':value=start(args.config,state,args.secrets_file,args.detach)
        elif args.operation=='check':load_settings(args.config,args.secrets_file);value=result('valid')
        else:value=control(state,args.operation)
    except HostingError as error:
        if error.field:
            print(json.dumps(dict(event='configuration_error',field=error.field,message='Check the configured field and private server inputs.')),flush=True)
        value=result(error.code,'error')
    except OSError:
        value=result('start_failed','error')
    write_result(args.result,value)
    print(json.dumps(value,separators=(',',':')),flush=True)
    return 1 if value['state']=='error' else 0


if __name__=='__main__':raise SystemExit(main())
