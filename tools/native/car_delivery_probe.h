#pragma once
#include <stdint.h>
#define DELIVERY_PROBE_MAGIC 0x44565031u
#define DELIVERY_PROBE_SECONDS 120u
/* status: 0 starting, 1 armed, 2 captured, 3 restored/drained, 4 failed. */
typedef struct DeliveryProbeShared {
    uint32_t magic,bytes;
    volatile uint32_t status,error;
    volatile uint64_t heartbeat,raw_calls;
    uint64_t caller_rva,manager,manager_vt_rva,parameters,out_address,label_address;
    uint32_t thread_id,owner_thread,mode,group;
    uint32_t model_before,type_before,model_after,type_after,read_mask;
    uint32_t reserved;
    uint64_t returned,out_request,request_vt_rva,copied_parameters;
    uint32_t copied_model,copied_type,return_matches_out,inflight;
} DeliveryProbeShared;
