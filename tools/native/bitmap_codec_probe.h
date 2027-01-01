#pragma once
#include <stdint.h>
#define BITMAP_ASSET_MAGIC 0x42435031u
#define BITMAP_ASSET_SECONDS 15u
typedef struct {
 char uri[256],normalized[256],resolved[256];
 uint64_t resource,resource_vt,texture;
 uint32_t submitted,resource_read,texture_read,state34,state35,pending44,bitmap_ac,ready;
 uint64_t payload_bytes,ever_payload_bytes;
 uint32_t payload_header_read,ever_seen_payload,resource_states_seen;
 float width,height;
 unsigned char bitmap_bytes[0xC8],resource_bytes[256],texture_bytes[64],payload_header[128],ever_payload_header[128];
} BitmapAssetCase;
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t started_ms,finished_ms,stage_ms,stage_utc;
 uint32_t owner_thread,cleanup_thread,polls,created,released,ready_count;
 volatile uint32_t stage,inflight,pending_job;
 BitmapAssetCase cases[4];
 uint32_t mount_checks,mount_lost,source_status,source_ready,mount_active,mount_refs;
} BitmapAssetProbeShared;
