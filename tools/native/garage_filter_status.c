/* Read-only status of our garage bridge. No injection, game memory access,
 * game input or UI mutation. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "accounts/garage_filter_shared.h"
static DWORD target(void)
{
    DWORD pid=0;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};
    if(Process32FirstW(snapshot,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) { if(pid) { pid=0;break; }pid=item.th32ProcessID; }
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);if(!pid)return 0;
    snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    MODULEENTRY32W module={.dwSize=sizeof(module)};BYTE digest[32];BOOL verified=FALSE;
    if(Module32FirstW(snapshot,&module))do {
        if(!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) {
            verified=hash_file(module.szExePath,digest) && !memcmp(digest,expected_digest,32);break;
        }
    }while(Module32NextW(snapshot,&module));
    CloseHandle(snapshot);return verified ? pid:0;
}
static uint32_t instance_tag(const unsigned char id[16])
{ uint32_t tag=2166136261u;for(unsigned i=0;i<16;i++)tag=(tag^id[i])*16777619u;return tag; }
void entry(void)
{
    DWORD pid=target();if(!pid) { puts("GARAGE_STATUS game=unavailable");ExitProcess(2); }
    WCHAR name[96],lock[96];garage_filter_names(pid,name,lock);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    if(!mapping) { puts("GARAGE_STATUS game=alive bridge=absent cleanup=finished");fflush(NULL);ExitProcess(0); }
    HANDLE mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
    const GarageFilterShared *view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
    if(!view || !mutex || WaitForSingleObject(mutex,1000)!=WAIT_OBJECT_0)ExitProcess(2);
    const size_t previous_bytes=(offsetof(GarageFilterShared,thumbnail_source_ready)+7)&~(size_t)7;
    const size_t thumbnail_bytes=(offsetof(GarageFilterShared,thumbnail_error)+sizeof(uint32_t)+7)&~(size_t)7;
    BOOL extended=view->bytes>=thumbnail_bytes;
    BOOL ok=view->magic==GARAGE_FILTER_MAGIC && view->bytes>=previous_bytes &&
        view->bytes<=sizeof(*view) && !(view->bytes&7);
    uint32_t selected_paint_kind=0,selected_paint_index=0,painted_rows=0;
    if(ok && view->view.count<=GARAGE_LIMIT)for(unsigned i=0;i<view->view.count;i++) {
        const GarageEntry *car=&view->view.cars[i];
        if(car->paint_kind)++painted_rows;
        if(auth_equal(car->id,view->selected_instance,16)) {
            selected_paint_kind=car->paint_kind;selected_paint_index=car->paint_index;
        }
    }
    if(ok)printf("GARAGE_STATUS game=alive bridge=present status=%u error=%u displayed=%u missing=%u producer_heartbeat=%s commit_serial=%llu commit_model=%u commit_tag=%08x selected_tag=%08x popup_options=%d popup_insertions=%u delivery_status=%u delivery_error=%u delivered_model=%u failed_delivery_model=%u catalogue_ready=%u catalogue_error=%u delivery_serial=%llu delivery_target=%u\n",
        view->status,view->error,view->displayed,view->missing,view->heartbeat ? "set":"cleared",
        (unsigned long long)view->committed.serial,view->committed.model,
        instance_tag(view->committed.instance),instance_tag(view->selected_instance),view->popup_options,view->popup_insertions,
        view->delivery_status,view->delivery_error,view->delivered_model,view->failed_delivery_model,
        view->catalogue_ready,view->catalogue_error,(unsigned long long)view->delivery_serial,view->delivery_target);
    if(ok)printf("GARAGE_PAINT painted_rows=%u selected_kind=%u selected_index=%u revision=%llu\n",
        painted_rows,selected_paint_kind,selected_paint_index,(unsigned long long)view->view.revision);
    if(ok && extended)printf("GARAGE_THUMBNAIL source_ready=%u mount_active=%u mount_refs=%u retiring=%u error=%u\n",
        view->thumbnail_source_ready,view->thumbnail_mount_active,view->thumbnail_mount_refs,
        view->thumbnail_retiring,view->thumbnail_error);
    const size_t perf_bytes=(offsetof(GarageFilterShared,perf_thumbnail_prepare_us)+sizeof(uint32_t)+7)&~(size_t)7;
    if(ok && view->bytes>=perf_bytes)printf("GARAGE_PERF page_ready_us=%u owner_max_us=%u projection_max_us=%u projections=%u mount_us=%u query_submit_us=%u query_ready_us=%u thumbnail_prepare_us=%u\n",
        view->perf_page_ready_us,view->perf_owner_max_us,view->perf_projection_max_us,view->perf_page_projections,
        view->perf_mount_us,view->perf_query_submit_us,view->perf_query_ready_us,view->perf_thumbnail_prepare_us);
    if(ok && view->bytes>=((offsetof(GarageFilterShared,render_keys)+sizeof(uint32_t)+7)&~(size_t)7))printf("GARAGE_RENDER state=%u error=%u model=%u index=%u ready=%u failed=%u keys=%u\n",
        view->render_state,view->render_error,view->render_model,view->render_index,
        view->render_ready,view->render_failed,view->render_keys);
    if(ok && view->bytes==sizeof(*view))for(unsigned i=0;i<view->view.count && i<GARAGE_LIMIT;i++) {
        const GarageEntry *car=&view->view.cars[i];
        if(car->model==view->active_car_model && auth_equal(car->id,view->active_car_instance,16))
            printf("GARAGE_ACTIVE_CAR model=%u instance=%08x paint_kind=%u paint_index=%u\n",car->model,
                instance_tag(car->id),car->paint_kind,car->paint_index);
    }
    if(ok && view->bytes==sizeof(*view))printf("GARAGE_CAR_BAR sampled_model=%u model=%u class=%u pi=%.6f installed=%u mount=%u error=%u\n",
        view->active_car_model,view->car_bar_model,view->car_bar_class,(double)view->car_bar_pi,
        view->car_bar_installed,view->car_bar_mount,view->car_bar_error);
    if(ok && view->bytes==sizeof(*view))printf("GARAGE_RESUME model=%u instance=%08x paint_kind=%u paint_index=%u\n",
        view->resume_model,instance_tag(view->resume_instance),view->resume_paint_kind,view->resume_paint_index);
    ReleaseMutex(mutex);if(view)UnmapViewOfFile(view);CloseHandle(mapping);CloseHandle(mutex);fflush(NULL);ExitProcess(ok ? 0:2);
}
