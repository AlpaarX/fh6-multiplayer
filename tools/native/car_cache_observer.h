#pragma once
#include <stdint.h>
#define CACHE_OBSERVER_MAGIC 0x43435032u
#define CACHE_OBSERVER_SECONDS 600u
/* 0 starting,1 armed,2 observed,3 restored/drained,4 failed. */
typedef struct CacheObserverShared {
    uint32_t magic,bytes;
    volatile uint32_t status,error;
    volatile uint64_t heartbeat,updates,wrong_thread,owner_updates;
    uint64_t module,module_vt_rva,control_block,request,request_vt_rva,parameters;
    uint32_t component_index,install_thread,restore_thread,expected_owner,update_thread,group_offset;
    uint32_t model,request_type,mode,group,status_before,status_after,model_after,type_after;
    uint32_t dt_bits,reads,restored,inflight,component_released,private_table_retained;
    uint64_t installed_ms,restored_ms,captured_ms,installed_utc,captured_utc,restored_utc;
    volatile uint64_t module_matches,module_mismatches,pending_entries,pending_typed,pending_status0;
    volatile uint64_t excluded_vt,excluded_status,excluded_mode,excluded_group,excluded_type;
    uint64_t current_module,last_pending_request,last_pending_parameters;
    uint32_t last_pending_model,last_pending_type,last_pending_mode,last_pending_group,last_pending_status;
} CacheObserverShared;
