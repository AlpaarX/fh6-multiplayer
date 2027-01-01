#pragma once
#include "accounts/garage_rows.h"
enum { GARAGE_ROWS_MAGIC=0x47525731,GARAGE_ROWS_SECONDS=30 };
typedef struct {
    uint32_t magic,bytes,status,error;
    uint64_t heartbeat;
    GarageRowsResult result;
} GarageRowsShared;
