#pragma once
#include <stdint.h>
enum { GARAGE_PROBE_MAGIC=0x47505231,GARAGE_PROBE_METHODS=24,GARAGE_PROBE_SECONDS=120 };
typedef struct {
    uint64_t reads,page_type,collection_type,methods[GARAGE_PROBE_METHODS];
} GarageProbeRow;
typedef struct { uint64_t raw,owner,missing,rejected; } GarageProbeStats;
typedef struct {
    uint32_t magic,bytes,status,error;
    uint64_t heartbeat;
    GarageProbeRow rows[3];
    GarageProbeStats stats[3];
} GarageProbeShared;
