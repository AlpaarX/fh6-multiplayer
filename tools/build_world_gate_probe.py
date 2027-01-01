#!/usr/bin/env python3
"""Build an isolated, bounded native spawn-blocker diagnostic. Never launches it."""
from pathlib import Path
import argparse
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HOST = r'''
static BOOL world_probe_prepare(Experiment *e,const Player *p)
{
    ULONG_PTR root,table,slots,owner=0,vt=0;
    if(!read_pointer(e->process,p->base+0xa882a18,&root) ||
       !read_pointer(e->process,root+8,&table) || !read_pointer(e->process,table+0xe8,&slots))return FALSE;
    for(unsigned i=0;i<1024;i++) {
        ULONG_PTR candidate=0,value=0;
        if(!read_exact(e->process,slots+i*16,&candidate,8))return FALSE;
        if(candidate && read_exact(e->process,candidate,&value,8) && value==p->base+0x6a5d010) {
            if(owner)return FALSE;
            owner=candidate;
        }
    }
    if(!owner)return FALSE;
    static const BYTE insert_bytes[]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0xd9};
    static const BYTE erase_bytes[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9};
    if(!equal_memory(e->process,p->base+0x3e6d190,insert_bytes,sizeof(insert_bytes)) ||
       !equal_memory(e->process,p->base+0x3e6e5c0,erase_bytes,sizeof(erase_bytes)))return FALSE;
    WorldSpawnGate s={0};s.api.owner=(void *)owner;s.api.owner_vtable=p->base+0x6a5d010;
    s.api.gate_vtable=p->base+0x6dd7870;
    s.api.block=(WorldGateChange)(p->base+0x3e6d190);s.api.unblock=(WorldGateChange)(p->base+0x3e6e5c0);
    const char *names[]={"TrafficSpawning","FestivalSpawning"};
    for(unsigned i=0;i<2;i++) {
        ULONG_PTR gate=0;uint64_t count=0,len=0,cap=0;char name[24]={0};
        if(!read_pointer(e->process,owner+0x1a0+i*8,&gate) ||
           !read_exact(e->process,gate,&vt,8) || vt!=s.api.gate_vtable ||
           !read_exact(e->process,gate+0x18,&count,8) || count>128 ||
           !read_exact(e->process,gate+0x58,&len,8) || len!=strlen(names[i]) ||
           !read_exact(e->process,gate+0x60,&cap,8))return FALSE;
        ULONG_PTR text=gate+0x48;
        if(cap>15 && !read_pointer(e->process,text,&text))return FALSE;
        if(!read_exact(e->process,text,name,len+1) || memcmp(name,names[i],len+1))return FALSE;
        s.api.gates[i]=(void *)gate;
    }
    snprintf(s.key.text,sizeof(s.key.text),"FH6MP_%08lx",(unsigned long)GetCurrentProcessId());
    s.key.length=strlen(s.key.text);s.key.capacity=15;s.requested=1;
    printf("WORLD_GATE_PREPARED owner=0x%llx traffic=0x%llx festival=0x%llx key=%s\n",
        (ULONGLONG)owner,(ULONGLONG)s.api.gates[0],(ULONGLONG)s.api.gates[1],s.key.text);fflush(NULL);
    return write_exact(e->process,e->allocation+MODULE_WORLD_GATE,&s,sizeof(s));
}
static BOOL world_probe_stop(Experiment *e)
{
    WorldSpawnGate s;
    if(!read_exact(e->process,e->allocation+MODULE_WORLD_GATE,&s,sizeof(s)))return FALSE;
    if(!s.api.owner)return TRUE;
    uint32_t stop=0;
    if(!write_exact(e->process,e->allocation+MODULE_WORLD_GATE+offsetof(WorldSpawnGate,requested),&stop,4))return FALSE;
    ULONGLONG report=GetTickCount64()+10000;
    for(;;) {
        if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)return FALSE;
        if(!read_exact(e->process,e->allocation+MODULE_WORLD_GATE,&s,sizeof(s)))return FALSE;
        if(!s.owned && s.status) {
            printf("WORLD_GATE_RESTORED owned=0 status=%u error=%u updates=%llu\n",s.status,s.error,s.updates);
            fflush(NULL);return TRUE;
        }
        if(GetTickCount64()>report) { puts("WORLD_GATE_CLEANUP_PENDING resume_if_paused=yes retaining_mapping=yes");fflush(NULL);report=GetTickCount64()+10000; }
        Sleep(20);
    }
}
'''

CLEAR_HOST = r'''
    WorldUnloadProbe unload={0};ULONG_PTR population=0,festival=0,traffic=0;
    for(unsigned i=0;i<1024;i++) {
        ULONG_PTR candidate=0,value=0;
        if(!read_exact(e->process,slots+i*16,&candidate,8))return FALSE;
        if(candidate && read_exact(e->process,candidate,&value,8) && value==p->base+0x6a5cd58) {
            if(population)return FALSE;population=candidate;
        }
    }
    static const BYTE traffic_code[]={0x48,0x8b,0x89,0x40,0x01,0,0,0x48,0x8b,0x01,0x48,0xff,0x60,0x28};
    static const BYTE festival_code[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10};
    if(!population || !read_pointer(e->process,population+0x120,&festival) ||
       !read_pointer(e->process,population+0x128,&traffic) ||
       !equal_memory(e->process,festival,&(ULONG_PTR){p->base+0x6501c68},8) ||
       !equal_memory(e->process,traffic,&(ULONG_PTR){p->base+0x6ddf780},8) ||
       !equal_memory(e->process,p->base+0x2174f10,traffic_code,sizeof(traffic_code)) ||
       !equal_memory(e->process,p->base+0x2174d20,festival_code,sizeof(festival_code)))return FALSE;
    unload.owner=(void *)population;unload.festival=(void *)festival;unload.traffic=(void *)traffic;
    unload.owner_vtable=p->base+0x6a5cd58;unload.festival_vtable=p->base+0x6501c68;unload.traffic_vtable=p->base+0x6ddf780;
    unload.clear_traffic=(WorldProbeClear)(p->base+0x2174f10);unload.clear_festival=(WorldProbeClear)(p->base+0x2174d20);
    if(!write_exact(e->process,e->allocation+MODULE_WORLD_UNLOAD,&unload,sizeof(unload)))return FALSE;
'''


def replace_once(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        raise RuntimeError(f'{path}: source anchor changed')
    path.write_text(text.replace(old, new, 1))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--clear-existing',action='store_true')
    args=parser.parse_args()
    stage = Path(tempfile.mkdtemp(prefix='fh6-spawn-gate-probe-'))
    for name in ('src', 'tools', 'tests', 'vendor'):
        shutil.copytree(ROOT / name, stage / name, ignore=shutil.ignore_patterns('__pycache__'))
    shutil.copy2(ROOT / 'Makefile', stage / 'Makefile')
    (stage / 'build').mkdir()
    for source in (ROOT / 'build').glob('*.h'):
        shutil.copy2(source, stage / 'build' / source.name)
    live = stage / 'src/audio/audio_live.c'
    replace_once(live, '#include "audio/audio_live.h"', '#include "audio/audio_live.h"\n#include "world_spawn_gate.h"\n#include "world_unload_probe.h"')
    replace_once(live, 'AudioLiveState spawn_audio_control;', 'AudioLiveState spawn_audio_control;\n__attribute__((section(".world_control"))) WorldSpawnGate spawn_world_gate;\n__attribute__((section(".world_control"))) WorldUnloadProbe spawn_world_unload;')
    replace_once(live, 'void SPAWN_ABI spawn_audio_tick(SpawnCommand *c,AudioLiveState *s,float dt)\n{', '''void SPAWN_ABI spawn_audio_tick(SpawnCommand *c,AudioLiveState *s,float dt)
{
    if(c->magic==SPAWN_MAGIC && spawn_world_gate.api.owner) {
        void *manager=AT(c->app,void *,0x1d0);
        int paused=!manager || AT(manager,unsigned char,0x38);
        world_spawn_gate_tick(&spawn_world_gate,paused,c->deadline && now()<c->deadline);
        if(spawn_world_unload.owner)
            world_unload_probe_tick(&spawn_world_unload,paused,spawn_world_gate.status==WORLD_GATE_APPLIED && spawn_world_gate.owned==3);
    }''')
    # The PIC compiler has only -Isrc; make this diagnostic header visible there.
    (stage / 'src/world_spawn_gate.h').write_text('#pragma once\n#include "world/world_spawn_gate.h"\n')
    (stage / 'src/world_unload_probe.h').write_text('#pragma once\n#include "world/world_ai_cleanup.h"\ntypedef WorldAiCleanup WorldUnloadProbe;\ntypedef WorldAiClear WorldProbeClear;\n#define world_unload_probe_tick world_ai_cleanup_tick\n')
    helper = stage / 'src/vehicles/vehicle_runtime.h'
    replace_once(helper, '#include "audio/audio_live.h"', '#include "audio/audio_live.h"\n#include "world_spawn_gate.h"\n#include "world_unload_probe.h"')
    host=HOST
    if args.clear_existing:
        host=host.replace('    return write_exact(e->process,e->allocation+MODULE_WORLD_GATE,&s,sizeof(s));',CLEAR_HOST+'\n    return write_exact(e->process,e->allocation+MODULE_WORLD_GATE,&s,sizeof(s));')
    replace_once(helper, '#include "vehicles/module_route.h"', '#include "vehicles/module_route.h"\n' + host)
    replace_once(helper, 'static BOOL sp_cleanup(Experiment *e, IntegrityGuard *g)\n{', '''static BOOL sp_cleanup(Experiment *e, IntegrityGuard *g)
{
    if(sp_module_route && e->allocation && !world_probe_stop(e))return FALSE;''')
    replace_once(helper, 'ok=sp_allocate(&e,&c);', 'ok=sp_allocate(&e,&c);\n    if(ok && mode==1 && sp_module_route)ok=world_probe_prepare(&e,&p);')
    replace_once(stage/'src/client/entry_runtime.h', 'sp_module_route=TRUE;sp_observe_ms=60000;', 'sp_module_route=TRUE;sp_observe_ms=30000;')
    replace_once(helper, 'printf("SPAWN_STATUS state=', '''if(mode==1 && sp_module_route) {
                WorldSpawnGate w;
                if(read_exact(e.process,e.allocation+MODULE_WORLD_GATE,&w,sizeof(w))) {
                    WorldUnloadProbe u={0};read_exact(e.process,e.allocation+MODULE_WORLD_UNLOAD,&u,sizeof(u));
                    printf("WORLD_GATE_STATUS status=%u error=%u owned=%u updates=%llu traffic_blockers=%llu festival_blockers=%llu unload_state=%u unload_error=%u\\n",w.status,w.error,w.owned,w.updates,w.blocked[0],w.blocked[1],u.state,u.error);fflush(NULL);
                }
            }
            printf("SPAWN_STATUS state=''')
    # Force regeneration so staged PIC code contains the diagnostic callback.
    (stage / 'build/module_hook.h').unlink(missing_ok=True)
    subprocess.run(['make', '-C', str(stage), 'build/spawn_once.exe'], check=True)
    (ROOT / 'diagnostics/world/spawn-gate-probe-build.txt').write_text(str(stage) + '\n')
    print(f'ISOLATED_WORLD_GATE_PROBE={stage / "build/spawn_once.exe"}')


if __name__ == '__main__':
    main()
