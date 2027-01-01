#!/usr/bin/env python3
"""Build an isolated native tire-mark replay diagnostic; never launch it."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def replace(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        raise RuntimeError(f'{path}: diagnostic source anchor changed')
    path.write_text(text.replace(old, new, 1))


def stage_probe(root=ROOT):
    root=Path(root)
    stage = Path(tempfile.mkdtemp(prefix='fh6-skid-probe-'))
    for name in ('src', 'tools', 'tests', 'vendor'):
        shutil.copytree(root/name, stage/name, ignore=shutil.ignore_patterns('__pycache__'))
    shutil.copy2(root/'Makefile', stage/'Makefile')
    (stage/'build').mkdir()
    for source in (root/'build').glob('*.h'):
        shutil.copy2(source, stage/'build'/source.name)
    for name in ('skid_probe.h','skid_probe_mode.h'):
        shutil.copy2(root/'tools/native'/name,stage/'src'/name)
    # This observer never enables audio/world policy. Its own callback avoids
    # linking their inlined controllers into the fixed remote-code region.
    shutil.copy2(root/'tools/native/skid_probe_callback.c',stage/'src/audio/audio_live.c')
    # Explicit input order preserves the normal world-control address even
    # when the optimizer emits the referenced diagnostic state first.
    replace(stage/'tools/build_spawn_hook.py', '*(.world_control)',
            '*(.world_control) *(.skid_probe_control)')
    replace(stage/'src/client/entry_runtime.h', 'void entry(void)\n{', '''#include "skid_probe_mode.h"
void entry(void)
{
    if(!skid_probe_observe_command(GetCommandLineW())) {
        puts("SKID_PROBE_REFUSED=only-module-observe-supported");ExitProcess(2);
    }''')
    # The legacy parser scans substrings in its entire command line. Feed it a
    # fixed validated argument so flags inside an executable path cannot act.
    replace(stage/'src/client/entry_runtime.h',
            'const WCHAR *cmd=GetCommandLineW();BOOL fixture_mode=FALSE;unsigned mode=0;',
            'const WCHAR *cmd=L" --module-observe";BOOL fixture_mode=FALSE;unsigned mode=0;')
    code = ','.join(str(b) for b in (root/'tests/fixtures/skid-native-producer.bin').read_bytes())
    host = r'''
static BOOL skid_probe_prepare(Experiment *e,const Player *p)
{
    char path[2048];SkidProbe s={0};ULONG_PTR m=0,physics=0;unsigned slot=42,matches=0;
    static const BYTE expected[]={NATIVE_PRODUCER_BYTES};
    if(!GetEnvironmentVariableA("FH6MP_SKID_PROBE_DATA",path,sizeof(path)))return FALSE;
    FILE *f=fopen(path,"rb");if(!f)return FALSE;
    BOOL valid=fread(s.commands,sizeof(s.commands),1,f)==1 && fgetc(f)==EOF;fclose(f);
    for(unsigned i=0;i<8 && valid;i++)valid=skid_probe_payload_valid(&s.commands[i]);
    if(!valid || !equal_memory(e->process,p->base+0x2a56040,expected,sizeof(expected)) ||
       !read_pointer(e->process,p->base+0xa8ac050,&m) ||
       !equal_memory(e->process,m,&(ULONG_PTR){p->base+0x6b91b78},8) ||
       !equal_memory(e->process,m+0x156540,&(ULONG_PTR){p->base+0x6b91ab8},8) ||
       !equal_memory(e->process,p->base+0x6b91ab8+0x40,&(ULONG_PTR){p->base+0x2a56040},8) ||
       !equal_memory(e->process,p->base+0x6b91ab8+0x38,&(ULONG_PTR){p->base+0x2a55fb0},8) ||
       !read_pointer(e->process,p->owner+0x7740,&physics) || physics!=p->physics)return FALSE;
    for(unsigned i=0;i<42;i++) {
        ULONG_PTR candidate=0;
        if(!read_exact(e->process,m+8+i*16,&candidate,8))return FALSE;
        if(candidate==physics) { slot=i;++matches; }
    }
    if(matches!=1)return FALSE;
    s.enabled=1;s.manager=(void *)m;s.manager_vtable=p->base+0x6b91b78;
    s.producer_vtable=p->base+0x6b91ab8;
    s.submit=(SkidProbeSubmit)(p->base+0x2a56040);s.stop=(SkidProbeStop)(p->base+0x2a55fb0);
    printf("SKID_PROBE_PREPARED local_slot=%u payloads=8 new_physics_registrations=0\n",slot);fflush(NULL);
    return write_exact(e->process,e->allocation+MODULE_SKID_PROBE,&s,sizeof(s));
}
'''.replace('NATIVE_PRODUCER_BYTES', code)
    helper = stage/'src/vehicles/vehicle_runtime.h'
    replace(helper, '#include "audio/audio_live.h"', '#include "audio/audio_live.h"\n#include "skid_probe.h"')
    replace(helper, 'static int sp_live(unsigned mode)', host+'\nstatic int sp_live(unsigned mode)')
    replace(helper, 'ok=sp_allocate(&e,&c);',
            'ok=sp_allocate(&e,&c);\n    if(ok && mode==1 && sp_module_route)ok=skid_probe_prepare(&e,&p);')
    replace(stage/'src/client/entry_runtime.h', 'sp_module_route=TRUE;sp_observe_ms=60000;', 'sp_module_route=TRUE;sp_observe_ms=15000;')
    replace(helper, '    if(target_exited) { physics.allocation=0;physics.installed=FALSE; }', '''    if(mode==1 && sp_module_route && e.allocation && !target_exited) {
        SkidProbe report={0};
        BOOL read=read_exact(e.process,e.allocation+MODULE_SKID_PROBE,&report,sizeof(report));
        printf("SKID_PROBE_RESULT phase=%u error=%u submitted=%u stopped=%u\\n",
            report.phase,report.error,report.submitted,report.stopped);fflush(NULL);
        if(!read || report.phase!=3 || report.submitted!=8 || report.stopped!=4)ok=FALSE;
    }
    if(target_exited) { physics.allocation=0;physics.installed=FALSE; }''')
    (stage/'build/module_hook.h').unlink(missing_ok=True)
    return stage


def main():
    stage=stage_probe()
    subprocess.run(['make', '-C', str(stage), 'build/spawn_once.exe'], check=True)
    record = ROOT/'diagnostics/world-sync/skid-probe-build.txt'
    record.parent.mkdir(parents=True,exist_ok=True)
    record.write_text(str(stage)+'\n')
    print(f'ISOLATED_SKID_PROBE={stage / "build/spawn_once.exe"}')


if __name__ == '__main__':
    main()
