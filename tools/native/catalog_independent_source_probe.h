#pragma once
#include <stdint.h>
#define CATALOG_PROBE_MAGIC 0x43495031u
#define CATALOG_PROBE_SECONDS 30u
typedef struct {
 uint64_t cell,object,buffer,length,capacity;
 unsigned char raw[16],object_bytes[32],pointed64[64],text[512];
 uint32_t pointed64_read;
} CatalogIndependentCell;
typedef struct {
 uint64_t source,source_vt,table,table_vt,schema,row_array,record;
 uint32_t column_count,row_count,row_index,model_matches,column[3],captured;
 unsigned char column_metadata[3][40];
 CatalogIndependentCell thumbnail[2];
} CatalogIndependentTable;
typedef struct CatalogIndependentSourceProbeShared {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t source,source_vt,data,data_vt,row,row_vt,started_ms,finished_ms;
 uint32_t owner_thread,create_thread,poll_thread,cleanup_thread,polls,ready,data_count;
 uint32_t model,id,row_index,source_pin_valid,row_released,source_released;volatile uint32_t inflight;
 uint64_t page,page_vt,provider,provider_vt,provider_data,stage_ms,stage_utc,query_entered_ms,query_returned_ms;
 uint64_t future,future_vt,future_result,predicate;uint32_t future_done,future_valid,data_reads;
 volatile uint32_t stage;uint32_t page_pinned,page_released,query_entered,query_returned,pending_job;
 uint32_t current_row_index,sources_released,current_source_released,independent,alias_mask;
 uint32_t mutation_pass,strings_assigned;
 uint64_t table_methods[32];
 CatalogIndependentTable tables[3],private_after;
} CatalogIndependentSourceProbeShared;
