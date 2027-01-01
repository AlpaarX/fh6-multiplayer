#pragma once
#include <stdint.h>
#define DELIVERY_TRIAL_LEGACY_MAGIC 0x44545431u
#define DELIVERY_TRIAL_LEGACY_SECONDS 600u
/* 0 starting,1 armed,2 observed,3 restored/drained,4 failed. */
typedef struct DeliveryTrialLegacyShared {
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
    uint32_t expected_source,target,prepare_error,source_unchanged,nonmodel_preserved,swapped,old_freed;
    uint32_t resource_model,name_ok,resource_ok,role_word_before,role_word_after,role_dword_before,role_dword_after;
    uint64_t original_parameters,second_parameters,resource_vt_rva;
} DeliveryTrialLegacyShared;
