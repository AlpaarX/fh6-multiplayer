#pragma once
#include <stdint.h>
#define URI_NORMALIZATION_MAGIC 0x554E5031u
#define URI_NORMALIZATION_CASES 9u
typedef struct {
 char input[256],normalized[512];
 uint64_t uri_vt,out_vt;
 uint32_t normalized_read,virtual_temp;
 unsigned char uri_bytes[0x48];
} UriNormalizationCase;
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t started_ms,finished_ms,stage_ms,stage_utc;
 uint32_t owner_thread,cleanup_thread,created,released,normalized,virtual_temp_cases;
 volatile uint32_t stage,inflight,pending_job;
 UriNormalizationCase cases[URI_NORMALIZATION_CASES];
} UriNormalizationShared;
