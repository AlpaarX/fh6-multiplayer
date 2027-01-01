#pragma once
#include <stdint.h>
#define PAINT_PALETTE_PROBE_MAGIC 0x50505033u
#define PAINT_PALETTE_MAX_BYTES (1024u*1024u)
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t expected_page,page,started_ms,finished_ms;
 uint32_t owner_thread,invoke_thread,model,before_active,after_active,requested,released,detached;
 volatile uint32_t inflight,pending;
 uint32_t source_refs_before,source_refs_after,source_unchanged,independent,colours,payload_bytes;
 uint32_t palette_count,selected_index;
 uint32_t first_reason,first_priority,first_map_valid,cache_present_before,cache_present_after,forced_serialize;
 int32_t first_indices[18];
 uint32_t working_payload_bytes,working_stream_type,working_map_after_valid;
 int32_t working_indices_after[18];
 char model_path[256];
 unsigned char payload[PAINT_PALETTE_MAX_BYTES];
 unsigned char working_payload[PAINT_PALETTE_MAX_BYTES];
} PaintPaletteProbeShared;
