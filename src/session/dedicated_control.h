#pragma once
/* Authenticated transport establishes authority before this pure codec/state.
 * No pointer, native method or remote-player identity appears in this ABI. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "session/session_wire.h"
#pragma pack(push,1)
typedef struct {
    char magic[8];uint64_t epoch,revision,recipient_stream;
    uint32_t flags,spawn_enabled;float position[3],basis[12];
} DedicatedControl;
typedef struct {
    char magic[8];uint64_t epoch,revision,recipient_stream;
    uint32_t world_status,actual_flags,spawn_status;
} DedicatedControlAck;
#pragma pack(pop)
_Static_assert(sizeof(DedicatedControl)==100,"dedicated control wire ABI");
_Static_assert(sizeof(DedicatedControlAck)==44,"dedicated acknowledgement wire ABI");
typedef struct {
    uint64_t epoch,local_stream;int received;
    DedicatedControl desired;
    uint32_t world_status,actual_flags,spawn_status;
} DedicatedControlState;
static void dedicated_control_bind(DedicatedControlState *state,uint64_t epoch,uint64_t stream)
{
    *state=(DedicatedControlState){.epoch=epoch,.local_stream=stream,.world_status=WORLD_PENDING};
}
static int dedicated_control_decode(const void *bytes,size_t count,DedicatedControl *out)
{
    if(count!=sizeof(*out))return 0;
    DedicatedControl packet;memcpy(&packet,bytes,sizeof(packet));
    if(memcmp(packet.magic,"FH6CTL02",8) || !packet.epoch || !packet.revision ||
       !packet.recipient_stream || (packet.flags&~WORLD_DISABLE_AI) || packet.spawn_enabled>1)return 0;
    NetSpawn spawn={.recipient_stream=packet.recipient_stream};
    memcpy(spawn.position,packet.position,sizeof(spawn.position));memcpy(spawn.basis,packet.basis,sizeof(spawn.basis));
    if(!spawn_wire_valid(&spawn))return 0;
    *out=packet;return 1;
}
/* 0 rejected, 1 identical retransmission, 2 newly accepted revision. */
static int dedicated_control_receive(DedicatedControlState *state,const void *bytes,size_t count)
{
    DedicatedControl packet;
    if(!dedicated_control_decode(bytes,count,&packet) || !state->epoch || !state->local_stream ||
       packet.epoch!=state->epoch || packet.recipient_stream!=state->local_stream)return 0;
    if(state->received) {
        if(packet.revision<state->desired.revision)return 0;
        if(packet.revision==state->desired.revision)return !memcmp(&packet,&state->desired,sizeof(packet));
    }
    state->desired=packet;state->received=1;state->world_status=WORLD_PENDING;
    state->actual_flags=0;state->spawn_status=0;return 2;
}
static int dedicated_control_bound(const DedicatedControlState *state,uint64_t epoch,uint64_t stream)
{
    return state->received && epoch && stream && state->epoch==epoch && state->local_stream==stream;
}
static int dedicated_control_world_complete(DedicatedControlState *state,uint64_t revision,uint32_t actual,uint32_t status)
{
    if(!state->received || revision!=state->desired.revision || status>WORLD_FAILED ||
       (actual&~WORLD_DISABLE_AI) || (status==WORLD_APPLIED && actual!=state->desired.flags))return 0;
    state->world_status=status;state->actual_flags=actual;return 1;
}
static int dedicated_control_spawn_complete(DedicatedControlState *state,uint64_t revision,uint32_t status)
{
    if(!state->received || revision!=state->desired.revision || !state->desired.spawn_enabled || status>3)return 0;
    /* Late/pending callbacks must not undo a completed placement. */
    if(state->spawn_status && status!=state->spawn_status)return 0;
    state->spawn_status=status;return 1;
}
static int dedicated_control_ack(const DedicatedControlState *state,DedicatedControlAck *out)
{
    if(!state->received)return 0;
    *out=(DedicatedControlAck){.epoch=state->epoch,.revision=state->desired.revision,
        .recipient_stream=state->local_stream,.world_status=state->world_status,
        .actual_flags=state->actual_flags,.spawn_status=state->spawn_status};
    memcpy(out->magic,"FH6ACK02",8);return 1;
}
