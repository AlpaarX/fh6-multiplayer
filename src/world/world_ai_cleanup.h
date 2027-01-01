#pragma once
#include <stdint.h>

/* One-time native AI cleanup. Host validates build, function bytes and ownership.
 * Invoke on an existing engine update, never on a newly created thread.
 * Does not own native callbacks/resources; native routines retain their own.
 */
typedef void (__attribute__((ms_abi)) *WorldAiClear)(void *);
typedef struct {
    uint32_t state, error;
    void *owner, *festival, *traffic;
    uint64_t owner_vtable, festival_vtable, traffic_vtable;
    WorldAiClear clear_traffic, clear_festival;
} WorldAiCleanup;

static inline void world_ai_cleanup_tick(WorldAiCleanup *p, int paused, int spawning_blocked)
{
    if (paused || !spawning_blocked || p->state) return;
    if (!p->owner || !p->festival || !p->traffic || !p->clear_traffic || !p->clear_festival ||
        *(uint64_t *)p->owner != p->owner_vtable ||
        *(void **)((unsigned char *)p->owner + 0x120) != p->festival ||
        *(void **)((unsigned char *)p->owner + 0x128) != p->traffic ||
        *(uint64_t *)p->festival != p->festival_vtable ||
        *(uint64_t *)p->traffic != p->traffic_vtable) {
        p->error = 1; p->state = 3; return;
    }
    p->state = 1;
    p->clear_traffic(p->owner);
    p->clear_festival(p->owner);
    p->state = 2;
}
