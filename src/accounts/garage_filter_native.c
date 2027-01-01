/* Server garage presentation only. No property hooks, save writes or native
 * garage ownership changes. Work and retained objects stay on the UI owner. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/garage_filter_native_api.h"
#include "accounts/garage_filter_shared.h"
#include "accounts/garage_filter_contract.h"
#include "accounts/garage_fault.h"
static HANDLE mapping,mutex;
static GarageFilterShared *shared,*input;
static GarageFilter *filter;
static volatile LONG running,pending,retired;
static AccountViewTicket applied_ticket;
static unsigned applied_mode;
static struct { unsigned live;uint64_t generation;unsigned char session[16]; } catalogue_cache_ticket;
static unsigned failed_session;static uint64_t failed_generation;static unsigned char failed_id[16];
static uint64_t gf_clock_us(void)
{
    static LONGLONG frequency;
    LARGE_INTEGER value;
    if(!frequency) { LARGE_INTEGER f;QueryPerformanceFrequency(&f);frequency=f.QuadPart; }
    QueryPerformanceCounter(&value);
    return (uint64_t)(value.QuadPart/frequency)*1000000+
        (uint64_t)(value.QuadPart%frequency)*1000000/(uint64_t)frequency;
}
static struct {
    void *page;uint64_t started;
    uint32_t ready_us,owner_max_us,projection_max_us,projections;
} gf_perf;
#include "accounts/garage_selection_native.h"
#include "accounts/garage_delivery_native.h"
#include "accounts/garage_thumbnail_render_native.h"
#include "accounts/garage_delivery_popup_native.h"
#include "accounts/garage_delivery_actions_native.h"
#include "accounts/garage_catalog_native.h"
#include "accounts/garage_thumbnail_catalog_native.h"
#include "accounts/garage_car_bar_native.h"
#include "accounts/garage_car_bar_driver_native.h"
static int clone_or_catalog(void *page,void *template_row,void **out)
{
    void *source=*(void **)((char *)template_row+0x60);uint32_t model=0;
    if(source && *(uintptr_t *)source==gf_image+0x6E4A060)
        return gf_model(template_row,&model) && gcf_row(page,model,out);
    return gf_clone(page,template_row,out);
}
static int guard(void)
{
    WCHAR path[2048];BYTE digest[32];gf_image=(uintptr_t)GetModuleHandleW(NULL);
    if(!GetModuleFileNameW(NULL,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return 0;
    IMAGE_DOS_HEADER *dos=(void *)gf_image;IMAGE_NT_HEADERS64 *nt=(void *)(gf_image+dos->e_lfanew);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || nt->Signature!=IMAGE_NT_SIGNATURE ||
       nt->FileHeader.TimeDateStamp!=0x6ABA8552 || nt->OptionalHeader.SizeOfImage!=0xB3C0000)return 0;
    static const uintptr_t checks[][2]={
        {0xAB13820,0x4D6E250},{0xAB13838,0x65AC3E8},{0xAB13848,0xAB13A70},
        {0xAB139A0,0x4D70F20},{0xAB139B8,0x6C2AA28},{0xAB139C8,0xAB13A70},
        {0xAB13420,0x4D6EA00},{0xAB13438,0x651B420},{0xAB13448,0xAB13A70},
        {0x7031E68,0x4DAC00},{0x7031E78,0x4EB450},{0x6E252E8,0x30B3B70}};
    for(unsigned i=0;i<sizeof(checks)/sizeof(checks[0]);i++) {
        uint64_t word=0;if(!gf_word(NULL,gf_image+checks[i][0],&word) || word!=gf_image+checks[i][1])return 0;
    }
    unsigned char bytes[1024],actual[32];
    for(unsigned i=0;i<sizeof(garage_filter_contracts)/sizeof(*garage_filter_contracts);i++) {
        SIZE_T got=0;unsigned n=garage_filter_contracts[i].bytes;
        if(n>sizeof(bytes) || !ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+garage_filter_contracts[i].rva),bytes,n,&got) || got!=n)return 0;
        auth_sha256(bytes,n,actual);if(memcmp(actual,garage_filter_contracts[i].sha256,32))return 0;
    }
    if(!gs_guard() || !gdn_guard())return 0;
    gcf_configure(gda_select);gf_finished_extension=gct_finished;
    gf_api.clone=clone_or_catalog;gf_api.create_model=gcf_row;gf_api.create_instance=gct_row;
    gf_api.instance_current=gct_instance_current;
    return 1;
}
typedef struct Work { const void *vtable; } Work;
static Work *clone(Work *,void *);
static void empty(Work *w) { (void)w; }
static int clear_filter(void)
{
    int existed=filter->page!=NULL;
    if(existed) {
        int attached=gf_page_attachment(filter->page);
        if(attached<0)return 0;
        if(attached) {
            /* Leaving while My Cars is open revokes the projection, then waits
             * for detachment. Do not retry the stopped selector strategy. */
            if(applied_mode!=2) {
                if(!garage_filter_withhold(filter,&gf_api,filter->page))return 0;
                applied_mode=2;
            }
            return 2;
        }
    }
    if(!garage_filter_clear(filter,&gf_api))return 0;
    applied_mode=0;memset(&applied_ticket,0,sizeof(applied_ticket));
    if(existed && WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) { ++shared->restores;ReleaseMutex(mutex); }
    return 1;
}
static void clear_status(uint32_t *status,uint32_t *error)
{
    int result=clear_filter();
    if(!result)*error=3;
    else if(result==2)*status=GARAGE_FILTER_CLEANUP_PENDING;
}
static void invoke(Work *w)
{
    uint64_t owner_started=gf_clock_us();
    (void)w;BOOL live=FALSE;uint32_t status=GARAGE_FILTER_WAITING,error=0;
    if(WaitForSingleObject(mutex,10)==WAIT_OBJECT_0) {
        uint64_t now=GetTickCount64();
        live=!retired && shared->magic==GARAGE_FILTER_MAGIC && shared->bytes==sizeof(*shared) &&
            shared->heartbeat && now>=shared->heartbeat && now-shared->heartbeat<=GARAGE_FILTER_TTL;
        if(live)memcpy(input,shared,sizeof(*input));ReleaseMutex(mutex);
    }
    if(gf_context()) {
        uint64_t now=GetTickCount64();void *page=NULL;
        int delivery_live=live && input->enabled && input->account.active &&
            garage_presentation_current(&input->view,&input->account,now);
        /* Detached catalogue sources contain native model data, never ownership.
         * Keep them only inside the current authenticated session. Page rows and
         * commands still finish on every leave; new projections revalidate the
         * current server inventory and create fresh page-bound commands. */
        if(!delivery_live || !catalogue_cache_ticket.live ||
           catalogue_cache_ticket.generation!=input->account.generation ||
           !auth_equal(catalogue_cache_ticket.session,input->account.session,16)) {
            gct_cache_clear();gcf_cache_clear();
            catalogue_cache_ticket.live=delivery_live;
            catalogue_cache_ticket.generation=input->account.generation;
            memcpy(catalogue_cache_ticket.session,input->account.session,16);
        }
        /* The native player request may arrive after My Cars has closed.
         * Delivery lifetime follows authentication, not page attachment. */
        if(!gdn_tick(delivery_live))error=10;
        (void)gtr_tick(gf_image,delivery_live,&input->view);
        if(live && input->enabled && input->account.active)gf_lookup_page(&page);
        if(live && failed_session && (failed_generation!=input->account.generation || !auth_equal(failed_id,input->account.session,16)))failed_session=0;
        if(!page || !live || !input->enabled || !input->account.active) {
            gf_perf.page=NULL;
            status=live ? GARAGE_FILTER_WAITING:GARAGE_FILTER_STOPPED;
            if(!gs_tick(0))error=9;
            clear_status(&status,&error);
        } else if(!gf_page_valid(page)) { if(!gs_tick(0))error=9;clear_status(&status,&error);if(!error && status!=GARAGE_FILTER_CLEANUP_PENDING)error=4; }
        else if(failed_session) { if(!gs_tick(0))error=9;clear_status(&status,&error);if(!error && status!=GARAGE_FILTER_CLEANUP_PENDING)error=failed_session; }
        else {
            if(gf_perf.page!=page) {
                memset(&gf_perf,0,sizeof(gf_perf));gf_perf.page=page;gf_perf.started=gf_clock_us();
            }
            BOOL current=garage_presentation_current(&input->view,&input->account,now);
            int catalogue_changed=current ? gcf_tick(page):0;
            int image_changed=current ? gct_tick(page,&input->view):0;
            if(image_changed && !gs_popup && !gdp_live_callbacks)catalogue_changed=1;
            BOOL already_presented=filter->page==page && applied_mode==1;
            BOOL presentation_ready=current && gcf_ready &&
                (already_presented || gct_presentation_ready(page,&input->view));
            unsigned mode=presentation_ready ? 1:2;
            AccountViewTicket ticket=account_view_ticket(&input->account);uint32_t count=0;
            BOOL same=!(presentation_ready && catalogue_changed) && filter->page==page && *(void **)((char *)page+0x4D0)==filter->display &&
                gf_count(filter->display,&count) && count==filter->count && applied_mode==mode &&
                applied_ticket.generation==ticket.generation && applied_ticket.revision==ticket.revision &&
                auth_equal(applied_ticket.session,ticket.session,16);
            if(!same) {
                uint64_t projection_started=gf_clock_us();
                if(presentation_ready ? garage_filter_apply(filter,&gf_api,page,&input->view,&input->account,now):
                             garage_filter_withhold(filter,&gf_api,page)) {
                    applied_ticket=ticket;applied_mode=mode;
                    if(presentation_ready)gct_applied(page);
                    if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) { ++shared->applies;ReleaseMutex(mutex); }
                } else {
                    error=failed_session=5;failed_generation=input->account.generation;memcpy(failed_id,input->account.session,16);
                }
                uint32_t elapsed=(uint32_t)(gf_clock_us()-projection_started);
                if(elapsed>gf_perf.projection_max_us)gf_perf.projection_max_us=elapsed;
                ++gf_perf.projections;
            }
            if(presentation_ready && !error && !gf_perf.ready_us)
                gf_perf.ready_us=(uint32_t)(gf_clock_us()-gf_perf.started);
            status=presentation_ready ? GARAGE_FILTER_APPLIED:current ? GARAGE_FILTER_WAITING:GARAGE_FILTER_WITHHELD;
            if(!gs_tick(presentation_ready && !error))error=9;
        }
        if(!filter->page)gct_finished(NULL);
        gcd_tick(delivery_live,now);
        /* Teardown may have just moved a completed source into its detached
         * cache. Revoke that owner too before reporting retirement complete. */
        if(!delivery_live) {gct_cache_clear();gcf_cache_clear();}
        if((retired || !live) && !gct_idle() && !error)status=GARAGE_FILTER_CLEANUP_PENDING;
        uint32_t owner_elapsed=(uint32_t)(gf_clock_us()-owner_started);
        if(owner_elapsed>gf_perf.owner_max_us)gf_perf.owner_max_us=owner_elapsed;
        if(WaitForSingleObject(mutex,10)==WAIT_OBJECT_0) {
            shared->status=error ? GARAGE_FILTER_ERROR:status;shared->error=error;
            shared->displayed=filter->count;shared->missing=filter->missing;
            shared->popup_options=gpo_last_result;shared->popup_insertions=gpo_insertions;
            shared->delivery_status=gdn_status;shared->delivery_error=gdn_error;
            shared->delivered_model=gdn_delivered_target;shared->failed_delivery_model=gdn_failed_target;
            shared->catalogue_ready=gcf_ready;shared->catalogue_error=gcf_last_error;
            shared->delivery_serial=gdn_token.serial;shared->delivery_target=gdn_token.target;
            shared->resume_model=gdn_delivered_token.target;
            memcpy(shared->resume_instance,gdn_delivered_token.instance,16);
            shared->resume_paint_kind=gdn_delivered_token.paint_kind;
            shared->resume_paint_index=gdn_delivered_token.paint_index;
            shared->thumbnail_source_ready=gct && gct->ready;
            shared->thumbnail_mount_active=gct && gct->mount.registered && !gct->mount.removed;
            shared->thumbnail_mount_refs=gct && gct->mount.filesystem ? gpm_u(gct->mount.filesystem+0x20):0;
            shared->thumbnail_retiring=gct && gct->retiring;
            shared->thumbnail_error=gct ? (gct->mount.error ? gct->mount.error:gct->failed):0;
            shared->perf_page_ready_us=gf_perf.ready_us;shared->perf_owner_max_us=gf_perf.owner_max_us;
            shared->perf_projection_max_us=gf_perf.projection_max_us;shared->perf_page_projections=gf_perf.projections;
            shared->perf_mount_us=gct_perf.mount_us;shared->perf_query_submit_us=gct_perf.query_submit_us;
            shared->perf_query_ready_us=gct_perf.query_ready_us;shared->perf_thumbnail_prepare_us=gct_perf.prepare_us;
            GarageThumbnailRenderStatus rendered=gtr_status();
            shared->render_state=rendered.state;shared->render_error=rendered.error;
            shared->render_model=rendered.model;shared->render_index=rendered.index;
            shared->render_ready=rendered.ready;shared->render_failed=rendered.failed;shared->render_keys=rendered.keys;
            shared->car_bar_model=gcb.model;shared->car_bar_error=gcb.error ? gcb.error:gcd.error;
            shared->car_bar_installed=gcb.installed;shared->car_bar_mount=gcd.mount.registered && !gcd.mount.removed;
            shared->car_bar_class=gcb.class_id;shared->car_bar_pi=gcb.pi;
            memset(shared->selected_instance,0,16);memset(shared->selected_session,0,16);
            shared->selected_model=0;shared->selected_generation=shared->selected_revision=0;
            if(filter->page && status==GARAGE_FILTER_APPLIED && !error) {
                void *selected=*(void **)((char *)filter->page+0x4C0);
                for(unsigned i=0;i<filter->count;i++)if(filter->rows[i]==selected) {
                    memcpy(shared->selected_instance,filter->instances[i].id,16);
                    memcpy(shared->selected_session,input->account.session,16);
                    shared->selected_generation=input->account.generation;shared->selected_revision=input->view.revision;
                    shared->selected_model=filter->instances[i].model;break;
                }
            }
            ReleaseMutex(mutex);
        }
    }
    InterlockedExchange(&pending,0);
}
static const void *type(Work *w) { (void)w;return &type; }
static void destroy(Work *w,unsigned char free_memory) { if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct {
    Work *(*clone)(Work *,void *);void (*empty)(Work *);void (*invoke)(Work *);
    const void *(*type)(Work *);void (*destroy)(Work *,unsigned char);
} table={clone,empty,invoke,type,destroy};
static Work *clone(Work *w,void *buffer)
{ (void)w;(void)buffer;Work *copy=HeapAlloc(GetProcessHeap(),0,sizeof(*copy));if(copy)copy->vtable=&table;return copy; }
static void queue(void)
{
    if(InterlockedCompareExchange(&pending,1,0))return;
    struct { Work inline_work;unsigned char storage[0x30];Work *work; } function={.inline_work={&table}};
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(GARAGE_FILTER_ADDRESS(0x38D2730)))(&function,0);
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96],lock[96];garage_filter_names(GetCurrentProcessId(),name,lock);
    mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!mutex || !shared)goto done;
    filter=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*filter));input=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*input));
    if(!filter || !input || !guard()) {
        if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) { shared->error=1;shared->status=GARAGE_FILTER_ERROR;ReleaseMutex(mutex); }goto done;
    }
    /* This opt-in candidate must retain the caller of the observed fault if
     * it recurs. The observer never suppresses or repairs an exception. */
    if(!garage_fault_init(gf_image)) {
        if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) { shared->error=8;shared->status=GARAGE_FILTER_ERROR;ReleaseMutex(mutex); }goto done;
    }
    InterlockedExchange(&retired,0);
    for(;;) {
        if(WaitForSingleObject(mutex,10)==WAIT_OBJECT_0) {
            uint64_t now=GetTickCount64();
            if(!shared->heartbeat || now<shared->heartbeat || now-shared->heartbeat>GARAGE_FILTER_TTL)InterlockedExchange(&retired,1);
            ReleaseMutex(mutex);
        }
        queue();Sleep(100);
        if(retired && !pending && !filter->page && !gs_popup && !gs_hooks &&
           !gdp_live_callbacks && !gcf_live_callbacks && gdn_idle() && gct_idle() && gtr_idle() && gcf_cache_idle() && !gct_cache && gcd_idle())break;
    }
done:
    if(input)HeapFree(GetProcessHeap(),0,input);input=NULL;
    if(filter)HeapFree(GetProcessHeap(),0,filter);filter=NULL;
    if(shared)UnmapViewOfFile(shared);shared=NULL;
    if(mapping)CloseHandle(mapping);mapping=NULL;if(mutex)CloseHandle(mutex);mutex=NULL;
    InterlockedExchange(&running,0);return 0;
}
__declspec(dllexport) DWORD WINAPI GarageFilterEnable(void *unused)
{
    (void)unused;if(InterlockedCompareExchange(&running,1,0))return retired ? ERROR_BUSY:0;
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);if(!thread) { InterlockedExchange(&running,0);return GetLastError(); }
    CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved)
{ (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);GarageFilterEnable(NULL); }return TRUE; }
