#!/usr/bin/env python3
"""Thirty-second native header trial with a disposable authenticated account.

No native save, keyboard/mouse input, production account or release is changed.
The UI bridge restores its getter slots after the producer leaves. Its code
remains resident so retained native strings/callbacks never enter unloaded code.
"""
import argparse
import json
import http.client
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import threading
import time
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from server.auth import AuthRelay
from server.config import Config
from server.services.accounts import AccountDirectory,account_capability,account_player_id,persistent_namespace
from server.services.economy import EconomyStore
from server.services.profiles import ProfileStore,ThreadingHTTPServer,handler
from tools.observe_pause_properties import observe


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True,help='Linux PID, validated by the fixed metadata observer')
    parser.add_argument('--proton',type=Path,default=Path.home()/'.local/share/Steam/steamapps/common/Proton - Experimental/proton')
    parser.add_argument('--prefix',type=Path,default=Path.home()/'.local/share/Steam/steamapps/compatdata/3750441605')
    parser.add_argument('--purchase',action='store_true',help='buy a disposable server car after ten seconds; verify idempotent debit and forged-price refusal')
    args=parser.parse_args()
    before=observe(args.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe')
    if before['state']!='ready':parser.exit(2,'Account trial: native descriptors are not ready\n')
    directory=Path(tempfile.mkdtemp(prefix='account-trial-',dir=ROOT/'diagnostics'))
    directory.chmod(0o700)
    def private(name,content):
        path=directory/name
        with path.open('x') as stream:stream.write(content)
        path.chmod(0o600)
        return path
    identity,key=secrets.token_bytes(16),secrets.token_bytes(32)
    envname='FH6_ACCOUNT_TRIAL_KEY';old=os.environ.get(envname);os.environ[envname]=key.hex()
    players=private('players.json',json.dumps({'schema':1,'players':[{'identity':identity.hex(),'key_env':envname,
        'enabled':True,'display_name':'Server Trial'}]}))
    sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);sock.bind(('127.0.0.1',0));sock.settimeout(.05)
    config=Config(directory/'server.ini','Disposable Account Trial','127.0.0.1','',sock.getsockname()[1],2,3,
        secrets.token_bytes(16),False,None,directory/'data','error',False,2,'authenticated',players)
    namespace=persistent_namespace(config.state_directory);store=EconomyStore(config.state_directory/'profiles.sqlite3')
    player=account_player_id(identity);store.issue_reward(namespace,player,'11'*16,123456,2200)
    store.transact(namespace,player,'claim',{'request':'22'*16,'revision':0,'reward':'11'*16})
    relay=AuthRelay(config);stop=threading.Event();errors=[]
    http_server=None;purchase_thread=None;purchase_result=None
    if args.purchase:
        store.set_catalog(namespace,1215,25000)
        accounts=AccountDirectory(players,config.room_key.hex(),namespace=namespace)
        http_server=ThreadingHTTPServer(('127.0.0.1',0),handler(ProfileStore(store.path),config.room_key.hex(),accounts=accounts))
        threading.Thread(target=http_server.serve_forever,daemon=True).start()
        def purchase():
            nonlocal purchase_result
            if stop.wait(10):return
            try:
                headers={'X-Room-Key':config.room_key.hex(),'Authorization':'Bearer '+account_capability(identity,key,config.room_key),
                         'Content-Type':'application/json'}
                body={'request':'33'*16,'revision':1,'model':1215,'catalog_version':1}
                def post(value):
                    connection=http.client.HTTPConnection('127.0.0.1',http_server.server_port,timeout=3)
                    try:
                        connection.request('POST','/v1/economy/buy',json.dumps(value),headers)
                        response=connection.getresponse();return response.status,json.loads(response.read())
                    finally:connection.close()
                status,receipt=post(body);retry_status,retry=post(body);forged_status,_=post({**body,'price':1})
                current=store.load(namespace,player)
                if (status,retry_status,forged_status)!=(200,200,400) or receipt!=retry or \
                        current['credits']!=98456 or current['revision']!=2 or len(current['cars'])!=1:
                    raise ValueError('Purchase acceptance failed')
                purchase_result={'credits':current['credits'],'revision':current['revision'],'owned_instances':len(current['cars']),
                                 'duplicate_same_receipt':receipt==retry,'forged_price_status':forged_status}
                private('purchase.json',json.dumps(purchase_result,indent=2))
                print(json.dumps({'event':'account-trial-purchase',**purchase_result}),flush=True)
            except Exception as error:errors.append('purchase:'+type(error).__name__)
        purchase_thread=threading.Thread(target=purchase,daemon=True);purchase_thread.start()
    def serve():
        try:
            while not stop.is_set():
                try:data,address=sock.recvfrom(2048)
                except socket.timeout:continue
                for target,packet in relay.receive(data,address,time.monotonic()):sock.sendto(packet,target)
        except Exception as error:errors.append(type(error).__name__)
    thread=threading.Thread(target=serve,daemon=True);thread.start()
    env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
         'STEAM_COMPAT_DATA_PATH':str(args.prefix),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all',
         'FH6MP_AUTH_ID':identity.hex(),'FH6MP_AUTH_KEY':key.hex(),'FH6MP_RELAY_PORT':str(config.port),'FH6MP_ACCOUNT_UI':'1'}
    log=private('client.log','');print(json.dumps({'event':'account-trial-start','directory':str(directory),
        'display_name':'Server Trial','credits':123456,'seconds':30}),flush=True)
    code=99
    try:
        with log.open('a') as output:
            result=subprocess.run([str(args.proton),'runinprefix',str(ROOT/'build/account-trial.exe')],env=env,
                cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=45)
            code=result.returncode
    finally:
        stop.set();thread.join(1);sock.close()
        if purchase_thread:purchase_thread.join(4)
        if http_server:http_server.shutdown();http_server.server_close()
        if old is None:os.environ.pop(envname,None)
        else:os.environ[envname]=old
    time.sleep(.5)
    try:after=observe(args.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe')
    except FileNotFoundError:
        after={'state':'process-exited','restoration':'not-applicable-process-allocations-gone'}
    private('result.json',json.dumps({'client_exit':code,'server_errors':errors,'before':before,'after':after,'purchase':purchase_result},indent=2))
    print(log.read_text(),end='')
    print(json.dumps({'event':'account-trial-complete','client_exit':code,'descriptors_restored':after['state']=='ready','server_errors':errors}),flush=True)
    return 0 if code==0 and not errors and after['state']=='ready' and (not args.purchase or purchase_result) else 1


if __name__=='__main__':raise SystemExit(main())
