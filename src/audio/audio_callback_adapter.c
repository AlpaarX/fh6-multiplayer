#include "audio/audio_callback_adapter.h"
#define CALLBACK_AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))

static AudioCallbackFunctor *SPAWN_ABI clone(const AudioCallbackFunctor *source,void *destination)
{
    /* Both native slots COPY. The native move wrapper destroys the old object
     * after slot+8 returns, balancing the extra lease. Do not clear source. */
    if(!source->runtime || !destination)return 0;
    AudioCallbackFunctor *copy=destination;
    copy->table=source->table;copy->runtime=source->runtime;copy->generation=source->generation;
    audio_bridge_acquire_callback(&copy->runtime->bridge);return copy;
}
static void SPAWN_ABI invoke(AudioCallbackFunctor *function,const AudioNativeCompletion *input)
{
    if(function->runtime)
        audio_bridge_publish(&function->runtime->bridge,function->generation,input);
}
static const void *SPAWN_ABI target_type(const AudioCallbackFunctor *function)
{ return &function->runtime->type_info; }
static void *SPAWN_ABI target(AudioCallbackFunctor *function)
{ return &function->runtime; }
static void SPAWN_ABI destroy(AudioCallbackFunctor *function,unsigned char heap)
{
    AudioCallbackRuntime *runtime=function->runtime;
    if(!runtime)return;
    SpFree free_functor=runtime->free_functor;
    function->runtime=0;
    audio_bridge_release_callback(&runtime->bridge);
    /* No access to runtime after dropping its lease. The PC/stack free guard
     * must still cover this tail, including the allocator call/return. */
    if(heap)free_functor(function,sizeof(*function));
}
int SPAWN_ABI audio_callback_initialize(AudioCallbackRuntime *runtime,uint64_t generation,
                              const void *type_info_vtable,SpFree free_functor)
{
    if(!runtime || !generation || !type_info_vtable || !free_functor)return 0;
    if(runtime->table.copy && !audio_bridge_quiescent(&runtime->bridge))return 0;
    *runtime=(AudioCallbackRuntime){0};audio_bridge_initialize(&runtime->bridge,generation);
    runtime->table=(AudioCallbackTable){clone,clone,invoke,target_type,destroy,target};
    runtime->type_info.vtable=type_info_vtable;
    const char name[]=".?AVFH6MPAudioCompletionBridge@@";
    for(unsigned i=0;i<sizeof(name);i++)runtime->type_info.name[i]=name[i];
    runtime->free_functor=free_functor;return 1;
}
int SPAWN_ABI audio_callback_make(AudioCallbackRuntime *runtime,AudioCallbackHolder *holder)
{
    if(!runtime || !holder || holder->active || runtime->table.copy!=clone ||
       runtime->table.destroy!=destroy || !runtime->bridge.generation ||
       __atomic_load_n(&runtime->bridge.cancelled,__ATOMIC_ACQUIRE))return 0;
    holder->local.functor=(AudioCallbackFunctor){&runtime->table,runtime,runtime->bridge.generation};
    audio_bridge_acquire_callback(&runtime->bridge);holder->active=&holder->local.functor;return 1;
}
int SPAWN_ABI audio_callback_copy(AudioCallbackHolder *out,const AudioCallbackHolder *source)
{
    if(!out || !source || out==source || out->active)return 0;
    if(source->active)out->active=source->active->table->copy(source->active,&out->local);
    return !source->active || out->active!=0;
}
void SPAWN_ABI audio_callback_destroy(AudioCallbackHolder *holder)
{
    if(!holder || !holder->active)return;
    AudioCallbackFunctor *function=holder->active;holder->active=0;
    function->table->destroy(function,function!=&holder->local.functor);
}
static int valid_car(const SpawnCommand *command,uint64_t generation,uint64_t thread)
{
    if(!command || !command->car || command->state!=SP_READY || command->cancel ||
       !thread || command->thread_id!=thread || command->new_generation!=generation ||
       !command->simulation || CALLBACK_AT(command->simulation,uint64_t,0)!=command->simulation_vt)return 0;
    void *vector=CALLBACK_AT(command->simulation,void *,0xd0);
    if(!vector)return 0;
    uint64_t begin=CALLBACK_AT(vector,uint64_t,0),end=CALLBACK_AT(vector,uint64_t,8),capacity=CALLBACK_AT(vector,uint64_t,16);
    if(!begin || end<begin || capacity<end || (end-begin)%8 || capacity-begin>8192)return 0;
    int found=0;
    for(uint64_t at=begin;at<end;at+=8)if(CALLBACK_AT(at,void *,0)==command->car) { found=1;break; }
    if(!found)return 0;
    if(CALLBACK_AT(command->car,uint64_t,0)!=command->vehicle_vt ||
       CALLBACK_AT(command->car,uint64_t,0x9450)!=command->simulation ||
       CALLBACK_AT(command->car,uint32_t,0x78e8)!=7)return 0;
    void *physics=CALLBACK_AT(command->car,void *,0x7740);
    if(!physics || CALLBACK_AT(physics,uint64_t,0)!=command->physics_vt)return 0;
    void *info=CALLBACK_AT(command->car,void *,0x2e0);
    return info && CALLBACK_AT(info,uint32_t,0x308)==generation &&
        CALLBACK_AT(info,uint32_t,0)==command->requested_car_id &&
        CALLBACK_AT(info,uint32_t,0x6b4)==7;
}
int SPAWN_ABI audio_callback_attach(AudioCallbackRuntime *runtime,const SpawnCommand *command,uint64_t thread,
                          const AudioAttachApi *api)
{
    if(!runtime)return AUDIO_ATTACH_REFUSED;
    if(!api || !api->attach || !api->audio_interface_vtable ||
       !valid_car(command,runtime->bridge.generation,thread)) {
        runtime->refused_reason=1;
        audio_bridge_cancel(&runtime->bridge);return AUDIO_ATTACH_REFUSED;
    }
    AudioCompletionCapture capture={0};
    if(!audio_bridge_take(&runtime->bridge,runtime->bridge.generation,&capture))
        return __atomic_load_n(&runtime->bridge.cancelled,__ATOMIC_ACQUIRE) ? AUDIO_ATTACH_REFUSED:AUDIO_ATTACH_WAITING;
    int valid=1;
    runtime->completion_status=capture.status;runtime->result_mask=0;
    for(unsigned i=0;i<3;i++) {
        if(capture.result[i].data)runtime->result_mask|=1u<<(i*2);
        if(capture.result[i].control)runtime->result_mask|=2u<<(i*2);
        if(!capture.result[i].data || !capture.result[i].control) { valid=0;runtime->refused_reason=2; }
    }
    if(capture.result[1].data)runtime->result_interface_vtable=CALLBACK_AT(capture.result[1].data,uint64_t,0);
    if(valid && runtime->result_interface_vtable!=api->audio_interface_vtable) { valid=0;runtime->refused_reason=3; }
    const unsigned empty_fields[]={0x8200,0x8208,0x8210,0x8228,0x8230,0x8238,0x8240};
    for(unsigned i=0;i<sizeof(empty_fields)/sizeof(empty_fields[0]);i++)
        if(CALLBACK_AT(command->car,uint64_t,empty_fields[i])) {
            valid=0;runtime->refused_reason=4;runtime->occupied_offset=empty_fields[i];
        }
    if(!valid) {
        audio_bridge_release_capture(&capture);audio_bridge_cancel(&runtime->bridge);return AUDIO_ATTACH_REFUSED;
    }
    AudioNativeCompletion completion={.status=capture.status,.resource=&capture.result[0],
        .audio_interface=capture.result[1],.telemetry=capture.result[2]};
    void *owner=command->car;api->attach(&owner,&completion);
    audio_bridge_release_capture(&capture);return AUDIO_ATTACH_DONE;
}
