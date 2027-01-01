/* Staged diagnostic callback only. The normal module trampoline still owns
 * original forwarding and the active counter. No audio/world/join work runs. */
#include "audio/audio_live.h"
#include "world/world_native.h"
#include "skid_probe.h"
__attribute__((section(".audio_control"))) AudioLiveState spawn_audio_control;
__attribute__((section(".world_control"))) WorldNativeState spawn_world_control;
__attribute__((section(".skid_probe_control"))) SkidProbe spawn_skid_probe;
static inline uint64_t skid_probe_now(void)
{
    unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
    return ((uint64_t)hi<<32)|lo;
}
void SPAWN_ABI spawn_audio_tick(SpawnCommand *c,AudioLiveState *unused,float dt)
{
    (void)unused;(void)dt;
    if(c->magic!=SPAWN_MAGIC || !spawn_skid_probe.enabled || !c->app)return;
    void *manager=*(void **)((unsigned char *)(uintptr_t)c->app+0x1d0);
    int paused=!manager || *(unsigned char *)((unsigned char *)manager+0x38);
    skid_probe_tick(c,&spawn_skid_probe,paused,c->deadline && skid_probe_now()<c->deadline);
}
