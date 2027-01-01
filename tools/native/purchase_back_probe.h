#pragma once
#include <stdint.h>
#define PURCHASE_BACK_PROBE_MAGIC 0x50425031u
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t expected_page,page,started_ms,finished_ms;
 uint32_t owner_thread,invoke_thread,model,before_active,after_active,requested,released,detached;
 volatile uint32_t inflight,pending;
} PurchaseBackProbeShared;
