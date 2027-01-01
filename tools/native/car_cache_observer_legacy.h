#pragma once
#include <stdint.h>
#define CACHE_OBSERVER_LEGACY_MAGIC 0x43435031u
#define CACHE_OBSERVER_LEGACY_SECONDS 120u
/* 0 starting,1 armed,2 observed,3 restored/drained,4 failed. */
typedef struct CacheObserverLegacyShared {
    uint32_t magic,bytes;
    volatile uint32_t status,error;
    volatile uint64_t heartbeat,updates,wrong_thread,owner_updates;
    uint64_t module,module_vt_rva,control_block,request,request_vt_rva,parameters;
    uint32_t component_index,install_thread,restore_thread,expected_owner,update_thread,group_offset;
    uint32_t model,request_type,mode,group,status_before,status_after,model_after,type_after;
    uint32_t dt_bits,reads,restored,inflight,component_released,private_table_retained;
} CacheObserverLegacyShared;
