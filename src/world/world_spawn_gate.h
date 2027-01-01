#pragma once
#include <stdint.h>
#include <stddef.h>

/* Native named spawn blockers. Call only from an existing native update after
 * host-side profile/ownership validation. Uses native blocker insertion and
 * erasure, never fabricates a native container or overwrites its size.
 */
#define WORLD_GATE_ABI __attribute__((ms_abi))
typedef struct { char text[16]; uint64_t length, capacity; } WorldGateString;
typedef void (WORLD_GATE_ABI *WorldGateChange)(void *, const WorldGateString *);
typedef struct {
    void *owner, *gates[2];
    uint64_t owner_vtable, gate_vtable;
    WorldGateChange block, unblock;
} WorldSpawnGateApi;
enum { WORLD_GATE_IDLE, WORLD_GATE_APPLIED, WORLD_GATE_RESTORED, WORLD_GATE_FAILED };
typedef struct {
    WorldSpawnGateApi api;
    WorldGateString key;
    volatile uint32_t requested, status;
    uint32_t owned, error;
    uint64_t updates, blocked[2];
} WorldSpawnGate;

static inline uint64_t world_gate_q(const void *p, size_t offset)
{ return *(const uint64_t *)((const unsigned char *)p + offset); }

static inline uint32_t world_gate_hash(const WorldGateString *key)
{
    uint32_t hash=0x811c9dc5;
    for (uint64_t i=0;i<key->length;i++)
        hash=(hash ^ (uint32_t)(int32_t)(signed char)key->text[i])*0x1000193;
    return hash;
}

/* Captured native unordered_set layout: sentinel+10, size+18; nodes contain
 * next/previous pointers then the uint32 key. Bound every traversal. */
static inline int world_gate_contains(const void *gate, uint32_t hash)
{
    uint64_t count=world_gate_q(gate,0x18), head=world_gate_q(gate,0x10);
    if (count>128 || head<0x10000 || (head&7)) return -1;
    uint64_t node=world_gate_q((void *)(uintptr_t)head,0);
    int found=0;
    for (uint64_t i=0;i<count;i++) {
        if (node==head || node<0x10000 || (node&7)) return -1;
        if (*(const uint32_t *)(uintptr_t)(node+0x10)==hash) found=1;
        node=world_gate_q((void *)(uintptr_t)node,0);
    }
    return node==head ? found : -1;
}

static inline int world_gate_identity(const WorldSpawnGate *s)
{
    const WorldSpawnGateApi *a=&s->api;
    return a->owner && a->gates[0] && a->gates[1] && a->block && a->unblock &&
        world_gate_q(a->owner,0)==a->owner_vtable &&
        world_gate_q(a->owner,0x1a0)==(uintptr_t)a->gates[0] &&
        world_gate_q(a->owner,0x1a8)==(uintptr_t)a->gates[1] &&
        world_gate_q(a->gates[0],0)==a->gate_vtable &&
        world_gate_q(a->gates[1],0)==a->gate_vtable;
}

static inline void world_spawn_gate_tick(WorldSpawnGate *s, int paused, int lease_valid)
{
    if (paused) return;
    ++s->updates;
    if (!world_gate_identity(s) || !s->key.length || s->key.length>15 ||
        s->key.capacity!=15 || s->key.text[s->key.length]) {
        s->error=1; s->status=WORLD_GATE_FAILED; return;
    }
    uint32_t hash=world_gate_hash(&s->key);
    int enable=s->requested && lease_valid && !s->error;
    if (enable && !s->owned) {
        /* Never take ownership of an existing blocker, including a collision. */
        for (unsigned i=0;i<2;i++) if (world_gate_contains(s->api.gates[i],hash)!=0) {
            s->error=2; s->status=WORLD_GATE_FAILED; return;
        }
    }
    if (enable) {
        for (unsigned i=0;i<2;i++) {
            unsigned bit=1u<<i;
            if (!(s->owned&bit)) {
                s->owned|=bit; /* retain cleanup responsibility on uncertain apply */
                s->api.block(s->api.gates[i],&s->key);
            }
            if (world_gate_contains(s->api.gates[i],hash)!=1) {
                s->error=3; enable=0; break;
            }
            s->blocked[i]=world_gate_q(s->api.gates[i],0x18);
        }
        if (enable) { s->status=WORLD_GATE_APPLIED; return; }
    }
    for (unsigned i=0;i<2;i++) if (s->owned&(1u<<i)) {
        int present=world_gate_contains(s->api.gates[i],hash);
        if (present<0) { s->error=4; continue; }
        if (present) s->api.unblock(s->api.gates[i],&s->key);
        if (world_gate_contains(s->api.gates[i],hash)==0) s->owned&=~(1u<<i);
        else s->error=5;
    }
    s->status=s->error || s->owned ? WORLD_GATE_FAILED:WORLD_GATE_RESTORED;
}
