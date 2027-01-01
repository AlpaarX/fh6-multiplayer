#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "skid_probe.h"
static void *expected_producer;static unsigned submits,stops;
static void SPAWN_ABI submit(void *p,const NativeSkidCommand *c)
{ assert(p==expected_producer && c->slot==3 && c->wheel<4 && !((uintptr_t)c&15));++submits; }
static void SPAWN_ABI stop(void *p,uint32_t slot,unsigned char wheel,uint32_t flags)
{ assert(p==expected_producer && slot==3 && wheel==stops && flags==0);++stops; }
int main(int argc,char **argv)
{
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);float atlas[8];
    assert(fread(atlas,sizeof(atlas),1,f)==1);
    unsigned char *manager=calloc(1,0x156600),*owner=calloc(1,0x9500);assert(manager && owner);
    uint64_t physics=0x12345678;SpawnCommand c={.source_owner=(uintptr_t)owner,.vehicle_vt=11,.physics_vt=physics,.simulation=22};
    *(uint64_t *)owner=c.vehicle_vt;*(uint64_t *)(owner+0x9450)=c.simulation;
    *(void **)(owner+0x7740)=&physics;
    *(uint64_t *)manager=33;*(uint64_t *)(manager+0x156540)=44;
    *(void **)(manager+8+3*16)=&physics;expected_producer=manager+0x156540;
    SkidProbe s={.enabled=1,.manager=manager,.manager_vtable=33,.producer_vtable=44,.submit=submit,.stop=stop};
    for(unsigned i=0;i<4;i++) {
        SkidTrailRecord r;SkidVertex v[2];SkidGeometry g;
        assert(fread(&r,sizeof(r),1,f)==1 && fread(v,sizeof(v),1,f)==1);
        assert(skid_geometry_decode(&r,v,atlas,&g));
        assert(skid_native_command(&g,17,i,1,&s.commands[i]));s.commands[i+4]=s.commands[i];
    }
    fclose(f);
    skid_probe_tick(&c,&s,1,1);assert(!s.phase && !submits && !stops);
    SkidProbe invalid=s;invalid.commands[7].material=4;
    skid_probe_tick(&c,&invalid,0,1);assert(invalid.phase==4 && !submits && !stops);
    invalid=s;skid_probe_tick(&c,&invalid,0,0);assert(invalid.phase==4 && !submits && !stops);
    *(void **)(manager+8+4*16)=&physics;invalid=s;
    skid_probe_tick(&c,&invalid,0,1);assert(invalid.phase==4 && !submits && !stops);
    *(void **)(manager+8+4*16)=NULL;
    skid_probe_tick(&c,&s,0,1);assert(s.phase==3 && s.submitted==8 && s.stopped==4 && submits==8 && stops==4);
    skid_probe_tick(&c,&s,0,1);assert(submits==8 && stops==4);
    free(manager);free(owner);puts("SKID_PROBE_ONCE_PAUSE_LEASE_IDENTITY_AND_VALIDATION=PASS");return 0;
}
