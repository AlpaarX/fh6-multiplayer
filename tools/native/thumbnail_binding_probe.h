#pragma once
#include <stdint.h>
#define THUMBNAIL_BINDING_PROBE_MAGIC 0x54425031u
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t page,row,started_ms,finished_ms,revision;
 uint32_t owner_thread,invoke_thread,model,bound,restored,released,selection_unchanged;
 volatile uint32_t inflight,pending,b8_calls,c0_calls,big_calls,small_calls,overridden_calls;
 uint32_t tag,held_ms;
} ThumbnailBindingProbeShared;
