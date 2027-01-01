#pragma once
#include <stdint.h>
#define CATALOG_PROBE_V2_MAGIC 0x43535032u
#define CATALOG_PROBE_V2_SECONDS 30u
typedef struct CatalogSourceProbeV2Shared {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t source,source_vt,data,data_vt,row,row_vt,started_ms,finished_ms;
 uint32_t owner_thread,create_thread,poll_thread,cleanup_thread,polls,ready,data_count;
 uint32_t model,id,row_index,source_pin_valid,row_released,source_released;volatile uint32_t inflight;
 uint64_t page,page_vt,provider,provider_vt,provider_data,stage_ms,stage_utc,query_entered_ms,query_returned_ms;
 volatile uint32_t stage;uint32_t page_pinned,page_released,query_entered,query_returned,pending_job;
} CatalogSourceProbeV2Shared;
