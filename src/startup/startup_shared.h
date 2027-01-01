#pragma once
#include <stdint.h>
enum { STARTUP_MAGIC=0x53545031 };
typedef struct {
    uint32_t refusal,count,failed_entry,flags;
    uint32_t types[5],writable,readable,reserved;
    double starts[5],durations[5];
    uint64_t path_length,path_capacity,config;
    char path[96];
    uint64_t caller,viewport,viewport_vt,renderer,renderer_vt;
    uint32_t callback_thread,owner_valid;
    uint64_t stop_video;
    uint32_t stop_frames;
} StartupDiagnostics;
typedef struct {
    uint64_t page;
    uint32_t owner_thread,stage,error,phase,ready,start_calls,continue_calls;
    uint32_t active,initial_setup,blocked,benchmark_pending;
    int32_t selected_index;
    uint32_t head_read_mask,head_match_mask;
    unsigned char helper_heads[3][16];
} StartupFlowDiagnostics;
typedef struct {
    uint32_t attempted,applied,error,step;
    uint64_t service,module,control;
    uint32_t thread,gate_before,gate_after,released,selector_ready,prepared,already_false;
} StartupHouseDiagnostics;
typedef struct {
    uint32_t magic,bytes,enabled,producer;
    uint64_t heartbeat;
    uint32_t status,error,hooked,called,entries,changed,restored;
    StartupDiagnostics diagnostic;
    uint32_t flow_enabled,flow_dispatch_installed,flow_dispatch_retired,flow_dispatch_error,flow_dispatch_active;
    StartupFlowDiagnostics flow;
    uint32_t stop_stage,flow_dispatch_pending;
    uint32_t context_calls,context_valid,context_thread,context_owner,context_active;
    uint64_t context_domain,context_current;
    StartupHouseDiagnostics house;
} StartupShared;
#ifdef _WIN32
static void startup_names(DWORD pid,WCHAR name[96],WCHAR lock[96])
{
    swprintf(name,96,L"Local\\FH6MP.Startup.1.%lu",pid);
    swprintf(lock,96,L"Local\\FH6MP.Startup.Lock.1.%lu",pid);
}
#endif
