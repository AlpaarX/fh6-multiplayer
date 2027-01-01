#pragma once
#include "vehicles/spawn_command.h"

/* Native MapElement ABI, verified against PE 6aba8552. Objects and their
 * geometry/tags stay on the game heap; no native view retains our callbacks.
 * The controller must run in the existing engine update callback. */
typedef struct { void *object,*control; } NativeMapRef;
typedef struct { char text[16]; uint64_t length,capacity; } NativeMapString;
typedef NativeMapRef *(SPAWN_ABI *MapLookup)(NativeMapRef *,const NativeMapString *);
typedef void *(SPAWN_ABI *MapConstruct)(void *);
typedef const char *(SPAWN_ABI *MapIntern)(const char *);
typedef void (SPAWN_ABI *MapTag)(void *,const char *,const char *);
typedef void (SPAWN_ABI *MapGeometry)(void *,const float *,const float *,float);
typedef void (SPAWN_ABI *MapMembership)(void *,void *);
typedef void *(SPAWN_ABI *MapDelete)(void *,unsigned);
typedef void (SPAWN_ABI *MapMutex)(void *);
typedef struct {
    uint32_t enabled,stop;
    uint64_t root_vtable,item_vtable,control_vtable;
    SpAlloc allocate;
    MapLookup lookup;
    MapConstruct construct;
    MapIntern intern;
    MapTag tag;
    MapGeometry geometry;
    MapMembership add,remove;
    MapMutex lock,unlock;
    MapDelete destroy;
} NativeMapApi;
typedef struct {
    NativeMapRef root;
    void *item;
    uint64_t updates;
    uint32_t registered,error;
    volatile uint32_t stopped;uint32_t reserved;
} NativeMapState;
_Static_assert(sizeof(NativeMapString)==32,"native short string layout");

#ifdef NATIVE_MAP_IMPLEMENTATION
#define NM_AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
#define NM_CODE __attribute__((section(".remote"),noinline))
/* Mirror std::shared_ptr's ordinary strong/weak release. lookup returns one
 * strong reference; the registry itself keeps only a weak reference. */
static NM_CODE void SPAWN_ABI native_map_release(NativeMapRef *ref)
{
    void *control=ref->control;
    ref->object=ref->control=0;
    if(control && __atomic_fetch_sub(&NM_AT(control,uint32_t,8),1,__ATOMIC_ACQ_REL)==1) {
        ((SpRef)NM_AT(NM_AT(control,void *,0),void *,0))(control);
        if(__atomic_fetch_sub(&NM_AT(control,uint32_t,12),1,__ATOMIC_ACQ_REL)==1)
            ((SpRef)NM_AT(NM_AT(control,void *,0),void *,8))(control);
    }
}
static NM_CODE int SPAWN_ABI native_map_clear(const NativeMapApi *api,NativeMapState *s)
{
    if(s->item) {
        if(s->registered) { api->remove(s->root.object,s->item);s->registered=0; }
        /* Native views must have dropped every item reference before deletion.
         * Keep ownership on an unexpected residual reference, and retry. */
        if(NM_AT(s->item,uint32_t,0x20)) { s->error=5;return 0; }
        api->destroy(s->item,1);s->item=0;
    }
    native_map_release(&s->root);return 1;
}
static NM_CODE void SPAWN_ABI native_map_tick(const NativeMapApi *api,NativeMapState *s,
                                             int ready,const float *position,float angle,unsigned world_map)
{
    if(!api->enabled)return;
    if(api->stop || !ready || s->error) {
        if(native_map_clear(api,s) && api->stop)__atomic_store_n(&s->stopped,1,__ATOMIC_RELEASE);
        return;
    }
    for(unsigned i=0;i<3;i++)if(!(position[i]>=-1000000 && position[i]<=1000000))return;
    if(position[1]<=-1000 || !(angle>=-3.142f && angle<=3.142f))return;
    if(!s->item) {
        NativeMapString name={{'d','e','f','a','u','l','t',0},7,15};
        api->lookup(&s->root,&name);
        if(!s->root.object || !s->root.control ||
           NM_AT(s->root.object,uint64_t,0)!=api->root_vtable ||
           NM_AT(s->root.control,uint64_t,0)!=api->control_vtable) {
            s->error=1;native_map_release(&s->root);return;
        }
        void *allocation=api->allocate(0x58);
        if(!allocation) { s->error=2;native_map_release(&s->root);return; }
        s->item=api->construct(allocation);
        if(NM_AT(s->item,uint64_t,0)!=api->item_vtable) { s->error=3;return; }
        /* Match the ordinary free-roam remote-player profile. No role or
         * controller state is changed on the physical proxy car. */
        static const char tags[][2][32]={
            {"type","vehicle"},{"game_state","free_roam"},
            {"car_controller_state","human"},{"friend_state","not_friends"},
            {"car_state","can_head_to_head"},{"link_skill_state","link_skill_off"},
            {"label_state","in_range"},{"universe_state","visible"},
            {"is_in_world_car","true"},{"local_player_game_state","free_roam"}
        };
        static const char world_type[]="vehicle_out_of_universe";
        for(unsigned i=0;i<sizeof(tags)/sizeof(tags[0]);i++)
            api->tag(s->item,api->intern(tags[i][0]),api->intern(world_map && !i ? world_type:tags[i][1]));
    }
    /* Native setters dirty the element's dependent view handles. Hold the
     * same recursive context mutex used by native registration/removal. */
    void *mutex=(unsigned char *)s->root.object+0x10;
    int locked=NM_AT(mutex,uint64_t,0)!=0;
    if(locked)api->lock(mutex);
    _Alignas(16) float point[4]={position[0],position[1],position[2],0};
    _Alignas(16) float offset[4]={0,0,0,0};
    api->geometry(s->item,point,offset,angle);
    if(locked)api->unlock(mutex);
    if(!s->registered) { api->add(s->root.object,s->item);s->registered=1; }
    ++s->updates;
}
#undef NM_AT
#undef NM_CODE
#endif
