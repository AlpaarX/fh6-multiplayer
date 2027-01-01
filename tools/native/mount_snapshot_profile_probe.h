#pragma once
#include <stdint.h>
#define MOUNT_PROFILE_MAGIC 0x4D505031u
typedef struct {
 uint32_t success,count,own,prefix_count;
 uint64_t ticks,reads,read_bytes,sum,xor_value;
 double milliseconds;
} MountProfileSample;
typedef struct {
 uint32_t magic,bytes;volatile uint32_t status,error;volatile uint64_t heartbeat;
 uint64_t started_ms,finished_ms,manager,frequency,callback_ticks;
 uint32_t owner_thread,invoke_thread,callback_count,manager_refs_before,manager_refs_pinned,manager_refs_before_release,manager_refs_after,manager_released;
 volatile uint32_t inflight,pending_job;
 uint32_t comparable;
 MountProfileSample full,fast;
} MountSnapshotProfileShared;
