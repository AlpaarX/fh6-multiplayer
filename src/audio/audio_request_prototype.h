#pragma once
#include "vehicles/spawn_command.h"

/* Supported-build layout from native 0x2ad10a0 / constructor 0x2a9f910.
 * Caller must retain the proxy and execute on its verified engine callback.
 * A completed request alone does not establish audible sound. */
enum { AUDIO_REQUEST_DATA_BYTES=0x568, AUDIO_REQUEST_ALLOCATION_BYTES=0x578,
       AUDIO_REQUEST_RENDER_REMOTE=1, AUDIO_REQUEST_RENDER_STANDALONE=0 };
typedef struct { void *data, *control; } AudioRequestRef;
typedef void *(SPAWN_ABI *AudioRequestCopy)(void *,void *);
typedef void *(SPAWN_ABI *AudioStringAssign)(void *,const char *,uint64_t);
typedef struct {
    uint64_t vehicle_vtable,physics_vtable,request_control_vtable;
    uint64_t event_control_vtable,resource_control_vtable;
    SpAlloc allocate;
    AudioStringAssign assign;
    SpDestroy destroy_string;
    AudioRequestCopy construct;
} AudioRequestApi;
typedef struct {
    /* Must come from the native identity allocator, not a car ID or a peer ID. */
    uint64_t audio_id;
    const char *instance_name;
    uint64_t instance_name_bytes;
    /* Native 0x29dfeb0's ten-byte configuration, preserved verbatim. */
    unsigned char configuration[10];
    signed char variation;
    unsigned char high_detail,engine_running,motor_kind,special_car;
    unsigned char option_26d6,option_230;
} AudioRequestOptions;
/* Returns 0 and transfers one strong reference to out. No owner fields change.
 * Native construction MOVES strings/shared handles and RETAINS physics. */
int SPAWN_ABI audio_request_prepare(void *owner,const AudioRequestApi *,
                                  const AudioRequestOptions *,AudioRequestRef *out);
/* Mirrors the supported native shared-control strong/weak release convention. */
void SPAWN_ABI audio_request_release(AudioRequestRef *);
