#pragma once
#include <stdint.h>
#define THUMBNAIL_MEMORY_PROBE_MAGIC 0x544D5031u
#define PAINT_CLONE_MAX_BYTES (2u*1024u*1024u)
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t expected_page,page,started_ms,finished_ms;
 uint32_t owner_thread,invoke_thread,model,before_active,after_active,requested,released,detached;
 volatile uint32_t inflight,pending;
 uint32_t source_refs_before,source_refs_after,source_unchanged,independent,colours,payload_bytes;
 uint32_t render_priority,render_yellow,memory_output,render_state;
 unsigned char payload[PAINT_CLONE_MAX_BYTES];
} ThumbnailMemoryProbeShared;
