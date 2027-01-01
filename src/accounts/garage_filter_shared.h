#pragma once
#include "accounts/garage_presentation.h"
enum { GARAGE_FILTER_MAGIC=0x47414631,GARAGE_FILTER_TTL=2000 };
enum { GARAGE_FILTER_STARTING=1,GARAGE_FILTER_WAITING=2,GARAGE_FILTER_STOPPED=3,
       GARAGE_FILTER_APPLIED=4,GARAGE_FILTER_WITHHELD=5,GARAGE_FILTER_ERROR=6,
       GARAGE_FILTER_CLEANUP_PENDING=7 };
/* An observed native Get In Car invocation, never a hover or authorization. */
typedef struct {
    uint64_t serial,generation,revision;
    unsigned char session[16],instance[16];
    uint32_t model;
} GarageSelectionCommit;
typedef struct {
    uint32_t magic,bytes,enabled,producer;
    uint64_t heartbeat;
    AccountView account;GaragePresentation view;
    uint32_t status,error,displayed,missing;
    uint64_t applies,restores;
    unsigned char selected_instance[16],selected_session[16];
    uint64_t selected_generation,selected_revision;
    uint32_t selected_model;
    GarageSelectionCommit committed;
    int32_t popup_options;
    uint32_t popup_insertions;
    uint32_t delivery_status,delivery_error,delivered_model,failed_delivery_model;
    uint32_t catalogue_ready,catalogue_error;
    uint64_t delivery_serial;
    uint32_t delivery_target;
    uint32_t thumbnail_source_ready,thumbnail_mount_active,thumbnail_mount_refs;
    uint32_t thumbnail_retiring,thumbnail_error;
    uint32_t perf_page_ready_us,perf_owner_max_us,perf_projection_max_us,perf_page_projections;
    uint32_t perf_mount_us,perf_query_submit_us,perf_query_ready_us,perf_thumbnail_prepare_us;
    uint32_t render_state,render_error,render_model,render_index,render_ready,render_failed,render_keys;
    uint32_t active_car_model;unsigned char active_car_instance[16];
    uint64_t active_car_deadline,active_car_generation;
    unsigned char active_car_session[16];
    uint32_t car_bar_model,car_bar_error,car_bar_installed,car_bar_mount;
    uint32_t car_bar_class;float car_bar_pi;
    /* Last successful native delivery; selection hint only, never a grant. */
    uint32_t resume_model;unsigned char resume_instance[16];
    uint32_t resume_paint_kind,resume_paint_index;
} GarageFilterShared;
#ifdef _WIN32
static void garage_filter_names(DWORD pid,WCHAR mapping[96],WCHAR mutex[96])
{
    swprintf(mapping,96,L"Local\\FH6MP.Garage.1.%lu",pid);
    swprintf(mutex,96,L"Local\\FH6MP.Garage.Lock.1.%lu",pid);
}
#endif
