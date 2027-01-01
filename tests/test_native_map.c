#define NATIVE_MAP_IMPLEMENTATION
#include "map/native_map.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef NATIVE_MAP_CAPTURED
#include <sys/mman.h>
#include "native_map_capture_fixture.h"
#define GAME_BASE UINT64_C(0x140000000)
static void *SPAWN_ABI game_ctor(void *p) { return ((MapConstruct)(GAME_BASE+0x268b640))(p); }
static void SPAWN_ABI game_free(void *p) { free(p); }
static void SPAWN_ABI game_handle_init(void *p) { *(uint64_t *)p=0; }
static void SPAWN_ABI game_handle_destroy(void *p) { assert(!*(uint64_t *)p); }
static void SPAWN_ABI game_vector_destroy(void *p) { assert(!*(uint64_t *)p); }
static void jump_stub(uint32_t rva,void *function)
{
    unsigned char *p=(void *)(GAME_BASE+rva);p[0]=0x48;p[1]=0xb8;
    memcpy(p+2,&function,8);p[10]=0xff;p[11]=0xe0;
}
static void captured_setup(void)
{
    assert(mmap((void *)GAME_BASE,0x2700000,PROT_READ|PROT_WRITE|PROT_EXEC,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void *)GAME_BASE);
    memcpy((void *)(GAME_BASE+0x268b640),nm_native_ctor,sizeof(nm_native_ctor));
    memcpy((void *)(GAME_BASE+0x2691cc0),nm_native_geometry,sizeof(nm_native_geometry));
    memcpy((void *)(GAME_BASE+0x26be100),nm_native_dirty,sizeof(nm_native_dirty));
    memcpy((void *)(GAME_BASE+0x268c050),nm_native_destroy,sizeof(nm_native_destroy));
    jump_stub(0x42e0d0,game_free);jump_stub(0x5dad10,game_handle_init);
    jump_stub(0x26a9740,game_handle_destroy);jump_stub(0x490a50,game_vector_destroy);
}
#endif

/* Lifecycle fixture: map views hold one reference until remove returns. All
 * callbacks use the Windows x64 ABI, including when run on the Linux host. */
static unsigned root_destroyed,control_deleted,added,removed,deleted,locks,unlocks;
static uint64_t root[32],control[4],control_table[2];
static int retain_after_remove;
static NativeMapApi api;
static void SPAWN_ABI root_destroy(void *p) { assert(p==control);++root_destroyed; }
static void SPAWN_ABI control_delete(void *p) { assert(p==control);++control_deleted; }
static void *SPAWN_ABI allocate(uint64_t n) { return calloc(1,n); }
static NativeMapRef *SPAWN_ABI lookup(NativeMapRef *out,const NativeMapString *name)
{
    assert(name->length==7 && name->capacity==15 && !strcmp(name->text,"default"));
    ++((uint32_t *)control)[2];*out=(NativeMapRef){root,control};return out;
}
static void *SPAWN_ABI construct(void *p) {
#ifdef NATIVE_MAP_CAPTURED
    return game_ctor(p);
#else
    *(uint64_t *)p=api.item_vtable;return p;
#endif
}
static const char *SPAWN_ABI intern(const char *s) { return s; }
static void SPAWN_ABI tag(void *p,const char *key,const char *value)
{
    assert(!((uint32_t *)p)[8]);
    if(!strcmp(key,"car_controller_state"))assert(!strcmp(value,"human"));
}
static void SPAWN_ABI geometry(void *p,const float *point,const float *delta,float angle)
{
    assert(locks==unlocks+1 && !delta[0] && !delta[1] && !delta[2]);
#ifdef NATIVE_MAP_CAPTURED
    ((MapGeometry)(GAME_BASE+0x2691cc0))(p,point,delta,angle);
#else
    float **positions=(float **)((char *)p+0x40),**angles=(float **)((char *)p+0x48);
    if(!*positions)*positions=calloc(8,sizeof(float));
    if(!*angles)*angles=calloc(2,sizeof(float));
    for(int i=0;i<4;i++)(*positions)[i]=(*positions)[i+4]=point[i];
    (*angles)[0]=(*angles)[1]=angle;*(uint32_t *)((char *)p+0x50)=2;
#endif
}
static void SPAWN_ABI add(void *context,void *p)
{
    assert(context==root && *(uint32_t *)((char *)p+0x50)==2);
    assert(!((uint32_t *)p)[8]);++((uint32_t *)p)[8];++added;
}
static void SPAWN_ABI remove_item(void *context,void *p)
{
    assert(context==root && ((uint32_t *)p)[8]==1);++removed;
    if(!retain_after_remove)--((uint32_t *)p)[8];
}
static void *SPAWN_ABI destroy(void *p,unsigned flags)
{
    assert(flags==1 && !((uint32_t *)p)[8] && removed==added);
#ifdef NATIVE_MAP_CAPTURED
    ((MapDelete)(GAME_BASE+0x268c050))(p,flags);
#else
    free(*(void **)((char *)p+0x40));free(*(void **)((char *)p+0x48));free(p);
#endif
    ++deleted;return 0;
}
static void SPAWN_ABI lock(void *p) { assert(p==root+2);assert(locks==unlocks);++locks; }
static void SPAWN_ABI unlock(void *p) { assert(p==root+2);assert(locks==unlocks+1);++unlocks; }
int main(void)
{
#ifdef NATIVE_MAP_CAPTURED
    captured_setup();jump_stub(0x42e0b0,allocate);
#endif
    control_table[0]=(uint64_t)root_destroy;control_table[1]=(uint64_t)control_delete;
    control[0]=(uint64_t)control_table;((uint32_t *)control)[2]=1;((uint32_t *)control)[3]=1;
    root[0]=0x123400;root[2]=1;
    api=(NativeMapApi){.enabled=1,.root_vtable=root[0],.item_vtable=0x567800,
        .control_vtable=control[0],.allocate=allocate,.lookup=lookup,.construct=construct,
        .intern=intern,.tag=tag,.geometry=geometry,.add=add,.remove=remove_item,
        .lock=lock,.unlock=unlock,.destroy=destroy};
#ifdef NATIVE_MAP_CAPTURED
    api.item_vtable=GAME_BASE+0x6b2e438;
#endif
    NativeMapState s={0};float point[3]={-7381.666f,158.718f,-2210.600f};
    native_map_tick(&api,&s,0,point,0,0);assert(!s.item && !added);
    native_map_tick(&api,&s,1,point,0,0);assert(s.item && s.registered && added==1 && s.updates==1);
    assert(((uint32_t *)control)[2]==2 && locks==unlocks);
    point[0]+=200;native_map_tick(&api,&s,1,point,1,0);
    assert(added==1 && s.updates==2 && (*(float **)((char *)s.item+0x40))[0]==point[0]);
    point[0]=NAN;native_map_tick(&api,&s,1,point,0,0);assert(s.updates==2 && !s.error);
    native_map_tick(&api,&s,0,point,0,0);assert(!s.item && !s.root.control && deleted==1 && removed==1);
    assert(((uint32_t *)control)[2]==1 && !root_destroyed && !control_deleted);
    /* Reconnect gets a fresh item. Residual view ownership prevents deletion. */
    point[0]=10;native_map_tick(&api,&s,1,point,0,0);assert(added==2);
    retain_after_remove=1;native_map_tick(&api,&s,0,point,0,0);
    assert(s.item && s.error==5 && !s.registered && removed==2 && deleted==1);
    ((uint32_t *)s.item)[8]=0;native_map_tick(&api,&s,0,point,0,0);
    assert(!s.item && deleted==2 && removed==2 && ((uint32_t *)control)[2]==1);
    retain_after_remove=0;s=(NativeMapState){0};native_map_tick(&api,&s,1,point,0,0);assert(added==3);
    api.stop=1;native_map_tick(&api,&s,1,point,0,0);
    assert(s.stopped && !s.item && !s.root.control && removed==3 && deleted==3);
    native_map_tick(&api,&s,1,point,0,0);assert(added==3);api.stop=0;
    /* Invalid context identity releases its reference before any allocation. */
    s=(NativeMapState){0};api.root_vtable++;
    native_map_tick(&api,&s,1,point,0,0);assert(s.error==1 && !s.item && ((uint32_t *)control)[2]==1);
    NativeMapRef final={root,control};native_map_release(&final);
    assert(root_destroyed==1 && control_deleted==1 && !final.object && !final.control);
    puts("NATIVE_MAP_FIXTURE PASS follow invalid-pose disconnect reconnect residual-view-ref context-identity shared-ownership");
}
