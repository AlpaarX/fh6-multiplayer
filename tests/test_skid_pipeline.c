#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "world/skid_source.h"
#include "world/skid_native.h"
static unsigned char *memory;static unsigned refs,adds,removes,submits,stops;
static NativeSkidCommand last_command;
static int read_memory(void *context,uint64_t address,void *out,size_t bytes)
{
    assert(context==memory);
    if(address<(uintptr_t)memory || bytes>0x10000 || address-(uintptr_t)memory>0x160000-bytes)return 0;
    memcpy(out,(void *)(uintptr_t)address,bytes);return 1;
}
static void SPAWN_ABI add(void *manager,void **physics,unsigned char automatic)
{
    assert(manager==memory && !automatic);++adds;
    for(unsigned i=0;i<42;i++)if(!*(void **)(memory+8+i*16)) {
        *(void **)(memory+8+i*16)=*physics;*(uint32_t *)(memory+16+i*16)=automatic;++refs;return;
    }
}
static void SPAWN_ABI remove_registration(void *manager,void **physics)
{
    assert(manager==memory);
    for(unsigned i=0;i<42;i++)if(*(void **)(memory+8+i*16)==*physics) {
        *(void **)(memory+8+i*16)=NULL;assert(refs);--refs;++removes;return;
    }
    assert(0);
}
static void SPAWN_ABI submit(void *producer,const NativeSkidCommand *c)
{
    assert(producer==memory+0x156540 && c->slot==0 && c->wheel==0 && !((uintptr_t)c&15));
    last_command=*c;++submits;
}
static void SPAWN_ABI finish(void *producer,uint32_t slot,unsigned char wheel,uint32_t flags)
{ assert(producer==memory+0x156540 && slot==0 && wheel==0 && !flags);++stops; }
int main(int argc,char **argv)
{
    assert(argc==3);FILE *f=fopen(argv[1],"rb");assert(f);float atlas[8];
    assert(fread(atlas,sizeof(atlas),1,f)==1);
    memory=calloc(1,0x160000);assert(memory);*(uint64_t *)memory=51;
    *(uint64_t *)(memory+0x156540)=52;memcpy(memory+0x5170,atlas,sizeof(atlas));
    SkidTrailRecord record;SkidVertex vertices[2];
    assert(fread(&record,sizeof(record),1,f)==1 && fread(vertices,sizeof(vertices),1,f)==1);fclose(f);
    record.active=0;
    uint64_t local_physics=0x12345678;*(uint64_t *)(memory+8+3*16)=local_physics;
    memcpy(memory+0x2b0+3*480,&record,sizeof(record));
    SkidSource source={0};SkidFrame frame={.recipient_stream=7,.sampled_us=10};
    assert(!skid_source_sample(&source,read_memory,memory,(uintptr_t)memory,local_physics,&frame));
    record.active=1;record.vertex+=2;
    memcpy(memory+0x2b0+3*480,&record,sizeof(record));
    memcpy(memory+0x5190+record.vertex*56,vertices,sizeof(vertices));
    assert(skid_source_sample(&source,read_memory,memory,(uintptr_t)memory,local_physics,&frame));
    assert(skid_frame_valid(&frame) && frame.wheels[0].flags==(SKID_POINT|SKID_RESET));
    assert(!skid_source_sample(&source,read_memory,memory,(uintptr_t)memory,local_physics,&(SkidFrame){0}));
    void *global=memory;uint64_t remote_physics=99;
    SkidNative native={.enabled=1,.pending=1,.global=&global,.manager_vtable=51,.producer_vtable=52,
        .add=add,.remove=remove_registration,.submit=submit,.finish=finish,.received_at=100,.frame=frame};
    float position[3];memcpy(position,frame.wheels[0].geometry.center,sizeof(position));
    skid_native_tick(&native,&remote_physics,1,120,1000,position);
    assert(native.owned && native.active==1 && adds==1 && refs==1 && submits==1 && last_command.reset==1);
    assert(*(uint32_t *)(memory+16)==0); /* Proxy physics never supplies local slip. */
    record.active=0;memcpy(memory+0x2b0+3*480,&record,sizeof(record));
    frame=(SkidFrame){.recipient_stream=7,.sampled_us=11};
    assert(skid_source_sample(&source,read_memory,memory,(uintptr_t)memory,local_physics,&frame));
    assert(skid_frame_valid(&frame) && frame.wheels[0].flags==SKID_STOP);
    native.frame=frame;native.received_at=130;native.pending=1;
    skid_native_tick(&native,&remote_physics,1,140,1000,position);
    assert(!native.active && stops==1 && refs==1);
    skid_native_tick(&native,&remote_physics,0,150,1000,position);
    assert(!native.owned && !refs && removes==1);
    skid_native_tick(&native,&remote_physics,0,160,1000,position);assert(removes==1);
    /* A registration belonging to the game cannot be borrowed or removed. */
    native.pending=1;
    native.frame=frame;native.frame.wheels[0].flags=SKID_POINT;
    SkidGeometry geometry;assert(skid_geometry_decode(&record,vertices,atlas,&geometry));
    native.frame.wheels[0].geometry=geometry;native.received_at=170;
    skid_native_tick(&native,(void *)(uintptr_t)local_physics,1,180,1000,position);
    assert(!native.owned && native.error==4 && adds==1 && removes==1);
    /* A real preceding native segment seeds a late/short skid. */
    f=fopen(argv[2],"rb");assert(f);assert(fread(atlas,sizeof(atlas),1,f)==1);
    SkidTrailRecord older,later;SkidVertex start[2],end[2];
    assert(fread(&older,sizeof(older),1,f)==1 && fread(start,sizeof(start),1,f)==1);
    assert(!fseek(f,32+4*192,SEEK_SET));
    assert(fread(&later,sizeof(later),1,f)==1 && fread(end,sizeof(end),1,f)==1);fclose(f);
    memcpy(memory+0x5170,atlas,sizeof(atlas));later.active=1;
    memcpy(memory+0x2b0+3*480,&later,sizeof(later));
    memcpy(memory+0x5190+older.vertex*56,start,sizeof(start));
    memcpy(memory+0x5190+later.vertex*56,end,sizeof(end));
    uint64_t node=(uintptr_t)(memory+0x112a10);memcpy(memory+0x151228,&node,8);
    *(uint64_t *)(memory+0x112a10)=(uint64_t)later.vertex|((uint64_t)older.vertex<<16);
    memset(&source,0,sizeof(source));frame=(SkidFrame){.recipient_stream=7,.sampled_us=20};
    assert(skid_source_sample(&source,read_memory,memory,(uintptr_t)memory,local_physics,&frame));
    assert(skid_frame_valid(&frame) && (frame.wheels[0].flags&SKID_SEED));
    native.frame=frame;native.received_at=210;native.pending=1;native.stop=0;
    memcpy(position,frame.wheels[0].geometry.center,sizeof(position));
    skid_native_tick(&native,&remote_physics,1,220,1000,position);
    assert(refs==1 && adds==2 && submits==3 && last_command.reset==0);
    skid_native_tick(&native,&remote_physics,1,900,1000,position);
    assert(!native.active && stops==2 && refs==1); /* Packet loss ends the strip, not the lease. */
    native.stop=1;skid_native_tick(&native,&remote_physics,1,910,1000,position);
    assert(!native.owned && !refs && removes==2);
    free(memory);puts("SKID_SOURCE_STOP_PROXY_ONLY_REGISTRATION_AND_CLEANUP=PASS");return 0;
}
