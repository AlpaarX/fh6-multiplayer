#include "audio/audio_completion_bridge.h"
#define AUDIO_COUNT(p,o) (*(uint32_t *)((unsigned char *)(p)+(o)))
enum { AUDIO_EMPTY,AUDIO_WRITING,AUDIO_READY,AUDIO_TAKEN };

static void retain(AudioRequestRef reference)
{
    if(reference.control)__atomic_add_fetch(&AUDIO_COUNT(reference.control,8),1,__ATOMIC_RELAXED);
}
void audio_bridge_initialize(AudioCompletionBridge *bridge,uint64_t generation)
{ *bridge=(AudioCompletionBridge){.generation=generation}; }
void audio_bridge_acquire_callback(AudioCompletionBridge *bridge)
{ __atomic_add_fetch(&bridge->callback_leases,1,__ATOMIC_RELAXED); }
void audio_bridge_release_callback(AudioCompletionBridge *bridge)
{ __atomic_sub_fetch(&bridge->callback_leases,1,__ATOMIC_RELEASE); }
int audio_bridge_publish(AudioCompletionBridge *bridge,uint64_t generation,const AudioNativeCompletion *input)
{
    __atomic_add_fetch(&bridge->active_calls,1,__ATOMIC_ACQUIRE);
    int accepted=0;
    if(!input || !input->resource || generation!=bridge->generation ||
       __atomic_load_n(&bridge->cancelled,__ATOMIC_ACQUIRE))goto done;
    AudioRequestRef incoming[3]={*input->resource,input->audio_interface,input->telemetry};
    for(unsigned i=0;i<3;i++)if(!!incoming[i].data!=!!incoming[i].control)goto done;
    uint32_t expected=AUDIO_EMPTY;
    if(!__atomic_compare_exchange_n(&bridge->phase,&expected,AUDIO_WRITING,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))goto done;
    /* Cancellation may race after the check. Publish anyway; only the engine
     * consumer may discard these references, after observing AUDIO_READY. */
    for(unsigned i=0;i<3;i++) { retain(incoming[i]);bridge->result[i]=incoming[i]; }
    bridge->status=input->status;
    __atomic_store_n(&bridge->phase,AUDIO_READY,__ATOMIC_RELEASE);accepted=1;
done:
    __atomic_sub_fetch(&bridge->active_calls,1,__ATOMIC_RELEASE);
    return accepted;
}
static int collect(AudioCompletionBridge *bridge,AudioCompletionCapture *capture)
{
    uint32_t expected=AUDIO_READY;
    if(!__atomic_compare_exchange_n(&bridge->phase,&expected,AUDIO_TAKEN,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return 0;
    capture->status=bridge->status;
    for(unsigned i=0;i<3;i++) { capture->result[i]=bridge->result[i];bridge->result[i]=(AudioRequestRef){0}; }
    return 1;
}
void audio_bridge_release_capture(AudioCompletionCapture *capture)
{
    for(unsigned i=0;i<3;i++)audio_request_release(&capture->result[i]);
    capture->status=0;
}
void audio_bridge_cancel(AudioCompletionBridge *bridge)
{
    __atomic_store_n(&bridge->cancelled,1,__ATOMIC_RELEASE);
    AudioCompletionCapture discarded={0};
    if(collect(bridge,&discarded))audio_bridge_release_capture(&discarded);
}
int audio_bridge_take(AudioCompletionBridge *bridge,uint64_t generation,AudioCompletionCapture *capture)
{
    if(generation!=bridge->generation || __atomic_load_n(&bridge->cancelled,__ATOMIC_ACQUIRE)) {
        audio_bridge_cancel(bridge);return 0;
    }
    for(unsigned i=0;i<3;i++)if(capture->result[i].data || capture->result[i].control)return 0;
    return collect(bridge,capture);
}
int audio_bridge_quiescent(const AudioCompletionBridge *bridge)
{
    if(!__atomic_load_n(&bridge->cancelled,__ATOMIC_ACQUIRE) ||
       __atomic_load_n(&bridge->callback_leases,__ATOMIC_ACQUIRE) ||
       __atomic_load_n(&bridge->active_calls,__ATOMIC_ACQUIRE))return 0;
    uint32_t phase=__atomic_load_n(&bridge->phase,__ATOMIC_ACQUIRE);
    return phase==AUDIO_EMPTY || phase==AUDIO_TAKEN;
}
