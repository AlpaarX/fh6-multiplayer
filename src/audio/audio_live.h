#pragma once
#include "audio/audio_callback_adapter.h"
typedef void *(SPAWN_ABI *AudioFactory)(AudioRequestRef *);
typedef void (SPAWN_ABI *AudioSubmit)(void *,AudioRequestRef *,AudioRequestRef *,AudioCallbackHolder *);
typedef void *(SPAWN_ABI *AudioConfiguration)(void *,void *,unsigned char,unsigned char);
typedef void *(SPAWN_ABI *AudioEnvironment)(void *,unsigned char);
typedef void *(SPAWN_ABI *AudioLookup)(void *,void **);
typedef void *(SPAWN_ABI *AudioSettings)(void);
typedef void (SPAWN_ABI *AudioParameters)(void *,void *,unsigned char,unsigned char,void *,float);
/* Native 0x350-byte detailed frame builder; trailing arguments use MS x64 stack ABI. */
typedef void *(SPAWN_ABI *AudioDetailedState)(void *,void *,void *,void *,const void *,void *,float,unsigned char,unsigned char);
typedef struct {
    AudioRequestApi request;
    AudioAttachApi attachment;
    SpFree free_functor;
    AudioFactory factory;
    AudioSubmit submit;
    AudioConfiguration configuration;
    AudioEnvironment environment;
    AudioLookup lookup;
    AudioSettings settings;
    AudioParameters parameters;
    AudioDetailedState detailed_state;
    uint64_t database_global,counter,type_info_vtable;
    unsigned sweep;
} AudioLiveApi;
enum { AUDIO_LIVE_IDLE,AUDIO_LIVE_LOADING,AUDIO_LIVE_ATTACHED,AUDIO_LIVE_STOPPING,AUDIO_LIVE_STOPPED };
typedef struct {
    uint32_t enabled,stop,status,error,safe_to_unhook;
    uint64_t owner,audio_id,started,updates;
    AudioLiveApi api;
    AudioCallbackRuntime callback;
    AudioRequestRef request;
    /* Native shared references moved from attachment; one controller owns updates. */
    AudioRequestRef instance_ref,telemetry;
    float peer_rpm;uint32_t peer_rpm_initialized;
    uint64_t wheel_progress;
    uint32_t wheel_initialized,wheel_audio_active;
    float wheel_source_phase[4],wheel_hold_phase[4],wheel_source_position[3];
} AudioLiveState;
void SPAWN_ABI spawn_audio_tick(SpawnCommand *,AudioLiveState *,float);

/* Host-only fast path after stop was published and the whole module callback
 * was observed inactive. Future entries see stop before any initialization.
 * This never replaces the external vtable/PC/register/stack unhook guards. */
static inline int audio_live_unstarted_after_stop(const AudioLiveState *s,uint32_t module_active)
{
    if(module_active || !s->stop || s->status!=AUDIO_LIVE_IDLE || s->error ||
       s->owner || s->audio_id || s->started || s->updates ||
       s->callback.table.copy || s->callback.bridge.generation ||
       s->callback.bridge.callback_leases || s->callback.bridge.active_calls ||
       s->request.data || s->request.control || s->instance_ref.data ||
       s->instance_ref.control || s->telemetry.data || s->telemetry.control)return 0;
    for(unsigned i=0;i<3;i++)
        if(s->callback.bridge.result[i].data || s->callback.bridge.result[i].control)return 0;
    return 1;
}
