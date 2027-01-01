#pragma once
/* Transient native delivery at the already-proved CarCache module Update.
 * Include after gf_image/gf_context/shared/mutex/retired and the shared garage
 * types. The ordinary supported-image guard must run before gdn_guard().
 *
 * Existing owner job: gdn_tick(live); shutdown: gdn_retire(), then gdn_idle().
 * Exact gs_action commit, WHILE holding producer mutex: gdn_arm(event,donor,now),
 * then publish that SAME event before delegating the original native action.
 * Refuse the absent-model action if arm fails. Never arm on hover or a timer.
 * Link the existing spawn_prepare_remote implementation separately; this file
 * neither duplicates stock preparation nor starts another worker/thread.
 */
#include "vehicles/remote_model.h"
enum {
    GDN_IDLE=0,GDN_ARMED=1,GDN_CLAIMED=2,GDN_DELIVERED=3,GDN_FAILED=4,GDN_CANCELLED=5
};
/* DELIVERED means the request owns the prepared descriptor. The existing
 * native-model sampling/server ACK must still establish successful use. */
enum {
    GDN_ERROR_NONE=0,GDN_ERROR_GUARD=1,GDN_ERROR_CONTEXT=2,GDN_ERROR_COMPONENT=3,
    GDN_ERROR_LIFETIME=4,GDN_ERROR_QUEUE=5,GDN_ERROR_AUTH=6,GDN_ERROR_DEADLINE=7,
    GDN_ERROR_ALLOCATION=8,GDN_ERROR_DESCRIPTOR=9,GDN_ERROR_REPLACED=10,GDN_ERROR_PAINT=11
};
typedef struct {
    uint64_t serial,generation,revision,deadline;
    unsigned char session[16],instance[16];
    uint32_t target,donor,paint_kind,paint_index;
} GarageDeliveryToken;
typedef struct {
    unsigned char original[0x6E0],before[0x6E0],after[0x6E0];
    SpawnCommand command;
} GarageDeliveryWorkspace;
static GarageDeliveryToken gdn_token,gdn_delivered_token;
static GarageDeliveryWorkspace *gdn_workspace;
static RemoteModelApi gdn_api;
static uintptr_t gdn_module,gdn_control,gdn_private_vt[28];
static uint32_t gdn_index,gdn_error,gdn_failed_target,gdn_delivered_target;
static uint64_t gdn_seen_serial,gdn_consumed_serial,gdn_updates;
static volatile LONG gdn_status,gdn_inflight;
static unsigned gdn_installed,gdn_held,gdn_guarded;
static void gdn_update(void *,float);
static int gdn_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=4096 &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static uintptr_t gdn_q(uintptr_t at)
{ uintptr_t value=0;gdn_read(at,&value,sizeof(value));return value; }
#include "accounts/garage_paint_native.h"
static DWORD gdn_owner(void)
{ DWORD value=0;gdn_read(gf_image+0xA96EEAC,&value,4);return value; }
static int gdn_guard(void)
{
    /* Full captured bytes from the live-proved V2 trial, represented as hashes.
     * These guards also cover deep-copy/destruction and stock resource roles. */
    static const struct { uintptr_t rva;unsigned bytes;unsigned char sha[32]; } contracts[]={
        {0x19e0d30,72,{0x03,0x80,0xb8,0x9d,0xd7,0xfd,0x0b,0xcb,0x81,0x20,0x45,0x8e,0x5b,0x84,0x51,0x21,0x6e,0x38,0xa1,0xf0,0x5e,0xb9,0x7f,0xec,0x2a,0xd9,0x99,0xa3,0xb0,0xf7,0x26,0x6f}},
        {0x19e7410,1370,{0x87,0x31,0x29,0x42,0xa2,0xb0,0x2f,0x09,0x14,0x25,0x16,0x0b,0xcb,0x23,0x22,0x4a,0xf8,0xbc,0x29,0xbb,0x5e,0x59,0xe4,0x34,0x27,0x2b,0x0a,0x19,0xe1,0x9e,0x02,0x7d}},
        {0x19e2990,413,{0x8c,0xb3,0x5c,0xc3,0x82,0x69,0x69,0x7b,0xd8,0x47,0x6e,0x1b,0xe5,0x93,0x7c,0x11,0xd3,0x29,0xc4,0xbd,0xa3,0xad,0xa5,0x83,0x4a,0xb4,0x53,0x0d,0xf8,0x01,0x4d,0x8c}},
        {0x19f2e50,180,{0x47,0x16,0x62,0x25,0x98,0xce,0x69,0xe6,0x83,0x60,0x9c,0x38,0x6f,0x1f,0x00,0x6c,0xf2,0xf2,0x81,0x02,0x94,0x38,0xf5,0xb6,0xb6,0x08,0x94,0xd7,0x10,0x55,0x98,0x12}},
        {0x19e5850,559,{0xaa,0xa7,0xe6,0x83,0x93,0xf1,0xc6,0x84,0x0c,0xff,0xf9,0xb6,0x7d,0xf9,0x6f,0xc6,0x8f,0x64,0xa4,0x26,0x51,0x26,0x6f,0x80,0xbb,0xfc,0x1e,0xb8,0x1d,0x43,0x8b,0x01}},
        {0x4914d00,1264,{0x35,0x4c,0x30,0xcf,0xa2,0x70,0x20,0x5d,0x01,0x4e,0xf7,0x84,0x7a,0x67,0xea,0x89,0x6b,0x0f,0x9d,0xc6,0x56,0x0a,0x90,0x3d,0x42,0x26,0x98,0x1e,0xb2,0xc2,0x62,0xe5}},
        {0x29849e0,1188,{0x10,0x93,0xe6,0x17,0xd7,0xe0,0x46,0x83,0x1e,0x0c,0x22,0xdd,0xdb,0x44,0x4c,0x5c,0x2f,0x30,0x46,0x18,0xd9,0xbe,0x71,0xd5,0xde,0x02,0x73,0xbb,0xb2,0xd5,0x08,0x36}},
        {0x2987b10,283,{0x0d,0x1a,0xd8,0x9c,0x73,0x10,0x0c,0x0c,0x10,0x54,0x23,0x49,0xe5,0x25,0x47,0x2b,0xa6,0xe1,0xdf,0x97,0xee,0x44,0x92,0xff,0xc6,0xb3,0x9b,0x79,0xb6,0xad,0x24,0xf5}},
        {0x96cad0,285,{0x74,0x04,0x31,0x1a,0x05,0x7e,0x19,0xd6,0xec,0xf1,0x4b,0xe0,0xd0,0x4e,0x12,0xb7,0x8c,0xf0,0x56,0x7f,0x62,0x0d,0xbe,0xea,0x1f,0xfd,0x95,0x78,0x3c,0x77,0xe5,0x60}},
        {0x4189f0,114,{0xc0,0x09,0xe0,0x86,0x79,0xb4,0x63,0xbe,0x09,0xcb,0x9e,0xfc,0xb2,0x77,0xad,0x05,0xca,0x06,0xfd,0x0d,0x74,0x20,0xd2,0x61,0x65,0xaa,0x20,0xdd,0x82,0x02,0x9a,0x9e}},
        {0x429840,91,{0xf7,0x81,0xfc,0xb1,0xda,0xab,0x7e,0x99,0xa2,0x49,0xf7,0x6f,0x9b,0xbf,0xcc,0x76,0x4e,0xe5,0xca,0xe5,0x7d,0x18,0x3a,0x4b,0x1c,0x91,0x34,0xb0,0x8d,0x6c,0x1f,0x48}},
        {0xbcc320,493,{0xc6,0xeb,0x38,0x3d,0xdf,0x8c,0x51,0x1f,0x96,0x59,0x13,0x27,0x06,0x18,0x6a,0xbc,0x7b,0x8e,0x08,0xf0,0xe6,0xb8,0xf8,0x9f,0xdd,0xdd,0xdb,0xcf,0xdd,0x96,0xd7,0xd4}},
        {0x7eb190,50,{0x95,0x09,0x09,0xf5,0x3f,0x45,0xbc,0x78,0x32,0x58,0x72,0x4d,0x67,0x8a,0xb6,0x9a,0x22,0xb9,0xd3,0xc7,0xbd,0x78,0x21,0x3b,0xf3,0xcf,0x48,0x5f,0xb7,0xf2,0x04,0x00}},
        {0x4918610,505,{0x0b,0xca,0x56,0x21,0x23,0x53,0x04,0x25,0xcc,0xe3,0x97,0xeb,0x69,0x20,0x34,0x05,0x61,0x6c,0x3c,0x95,0xcf,0x54,0x48,0xc4,0xc7,0x03,0x52,0x2a,0xd4,0xe0,0x15,0xc0}},
        {0x4912530,134,{0x6a,0xc6,0xd0,0x52,0xc3,0xf0,0x83,0x59,0x7e,0xba,0x52,0x5d,0xe7,0x2e,0x50,0x63,0x09,0x69,0x9e,0xa7,0xe4,0x67,0x41,0x36,0x5c,0xac,0xfd,0xb3,0x91,0xc8,0xed,0x63}},
        {0x42e0b0,16,{0x7b,0xad,0x65,0x9c,0x7d,0x34,0x70,0x76,0x97,0xf6,0xd1,0x36,0x39,0x2b,0x60,0x00,0xba,0xec,0x21,0x00,0xfc,0x7d,0x94,0xc1,0x44,0xfd,0x59,0x32,0xf0,0x5d,0xb6,0xd4}},
        {0x42e0d0,40,{0xcb,0xa0,0x30,0xb4,0x53,0x4f,0xf7,0x89,0x82,0x36,0x3a,0x29,0x4f,0x4c,0x1e,0x7f,0x05,0xf1,0x6f,0xc9,0xba,0x1e,0xa8,0x31,0x44,0x13,0xa5,0x3d,0x7e,0xed,0x18,0x64}},
        {0x19fa040,222,{0xa6,0xc4,0xb3,0x26,0x21,0x25,0xf3,0x5c,0x41,0x81,0x07,0x7e,0x9c,0x8f,0x72,0xe8,0xc9,0x6b,0xf6,0x2e,0xda,0x08,0xf4,0xae,0x7e,0x7d,0xd7,0xbf,0x65,0x74,0x47,0xce}},
    };
    unsigned char bytes[1370],digest[32];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++) {
        if(contracts[i].bytes>sizeof(bytes) || !gdn_read(gf_image+contracts[i].rva,bytes,contracts[i].bytes))return 0;
        auth_sha256(bytes,contracts[i].bytes,digest);if(memcmp(digest,contracts[i].sha,32))return 0;
    }
    static const uintptr_t methods[28]={0x7BC20E8,0x19DF560,0x19E1060,0x415F50,0x42EA40,0x42EA40,0x42EA40,
        0x42EA40,0x42EA40,0x4438A0,0x42EA40,0x42EA40,0x404A060,0x404CC80,0x19E1BB0,0x42EA40,
        0x42FFA0,0x430050,0x42EA40,0x19E0D30,0x447080,0x42EA40,0x42EA40,0x42EA40,0x42EA40,
        0x441620,0x441620,0x404B200};
    for(unsigned i=0;i<28;i++) {
        uintptr_t expected=gf_image+methods[i];
        if(gdn_q(gf_image+0x693C1B0+i*8)!=expected)return 0;
        gdn_private_vt[i]=expected;
    }
    gdn_private_vt[1+0x90/8]=(uintptr_t)gdn_update;gdn_guarded=1;return 1;
}
static int gdn_locate(uintptr_t *module,uintptr_t *control,uint32_t *index)
{
    uintptr_t root=gdn_q(gf_image+0xA882A18),context=root ? gdn_q(root+8):0;
    if(!context || gdn_q(context)!=gf_image+0x6E100A0 || !gdn_read(gf_image+0xA812D90,index,4) || *index>=1024)return 0;
    uintptr_t slots=gdn_q(context+0xE8),at=slots+(uintptr_t)*index*16;
    if(!slots)return 0;
    *module=gdn_q(at);*control=gdn_q(at+8);
    return *module && *control && gdn_q(*module)==gf_image+0x693C1B8 &&
        gdn_q(at)==*module && gdn_q(at+8)==*control;
}
static int gdn_hold(uintptr_t control)
{
    LONG strong=0,weak=0;uintptr_t table=gdn_q(control);
    if(table!=gf_image+0x6A5A6B0 || gdn_q(table)!=gf_image+0x6DDEC0 || gdn_q(table+8)!=gf_image+0x41AE50 ||
       !gdn_read(control+8,&strong,4) || !gdn_read(control+12,&weak,4) || weak<=0 || weak>0x100000)return 0;
    for(unsigned i=0;i<8 && strong>0 && strong<0x100000;i++) {
        LONG observed=InterlockedCompareExchange((volatile LONG *)(control+8),strong+1,strong);
        if(observed==strong)return 1;strong=observed;
    }
    return 0;
}
static void gdn_release(void)
{
    if(!gdn_held)return;gdn_held=0;
    uintptr_t table=gdn_q(gdn_control);
    if(InterlockedDecrement((volatile LONG *)(gdn_control+8))==0) {
        ((void (*)(void *))gdn_q(table))((void *)gdn_control);
        if(InterlockedDecrement((volatile LONG *)(gdn_control+12))==0)
            ((void (*)(void *))gdn_q(table+8))((void *)gdn_control);
    }
}
static int gdn_component_matches(void)
{
    uintptr_t root=gdn_q(gf_image+0xA882A18),context=root ? gdn_q(root+8):0;
    if(!context || gdn_q(context)!=gf_image+0x6E100A0 || gdn_index>=1024)return 0;
    uintptr_t slots=gdn_q(context+0xE8),at=slots+(uintptr_t)gdn_index*16;
    return slots && gdn_q(at)==gdn_module && gdn_q(at+8)==gdn_control &&
        gdn_q(gdn_module)==(uintptr_t)(gdn_private_vt+1);
}
static int gdn_prepare_api(void)
{
    uintptr_t app=gdn_q(gf_image+0xA82A8C0),hub=gdn_q(gf_image+0xA8AC0C8);
    uintptr_t builder=app ? gdn_q(app+0x1D8):0,database=hub ? gdn_q(hub+0x160):0;
    if(!app || gdn_q(app)!=gf_image+0x6572530 || !hub || gdn_q(hub)!=gf_image+0x6572530 ||
       !builder || gdn_q(builder)!=gf_image+0x64B1870 || gdn_q(gf_image+0x64B1870+0x40)!=gf_image+0x96CAD0 ||
       !database || gdn_q(database)!=gf_image+0x6C944B0 ||
       gdn_q(gf_image+0x6C944B0+0x10)!=gf_image+0x53FDB0 ||
       gdn_q(gf_image+0x6C944B0+0x18)!=gf_image+0x53D500)return 0;
    gdn_api=(RemoteModelApi){.builder=builder,.builder_vt=gf_image+0x64B1870,.database_global=gf_image+0xA8AC0C8,
        .name=(SpModelName)(GARAGE_FILTER_ADDRESS(0x96CAD0)),.string_destroy=(SpDestroy)(GARAGE_FILTER_ADDRESS(0x4189F0)),
        .assign=(SpStringAssign)(GARAGE_FILTER_ADDRESS(0x429840)),.stock_upgrades=(SpDestroy)(GARAGE_FILTER_ADDRESS(0xBCC320)),
        .stock_parts=(SpStockParts)(GARAGE_FILTER_ADDRESS(0x7EB190)),.stock_data=(SpStockData)(GARAGE_FILTER_ADDRESS(0x4918610))};
    return 1;
}
/* Call with producer mutex held. Inventory/identity values cannot supply native
 * addresses. Later callbacks must additionally match the published commit. */
static int gdn_owned(const GarageSelectionCommit *event,uint64_t now)
{
    if(!shared || retired || shared->magic!=GARAGE_FILTER_MAGIC || shared->bytes!=sizeof(*shared) ||
       !shared->enabled || !shared->heartbeat || now<shared->heartbeat || now-shared->heartbeat>GARAGE_FILTER_TTL ||
       !garage_presentation_current(&shared->view,&shared->account,now) ||
       event->generation!=shared->account.generation || event->revision>shared->view.revision ||
       !auth_equal(event->session,shared->account.session,16))return 0;
    for(unsigned i=0;i<shared->view.count;i++)if(shared->view.cars[i].model==event->model &&
       auth_equal(shared->view.cars[i].id,event->instance,16))return 1;
    return 0;
}
/* The producer mutex is held. Resolve appearance only by the exact owned ID. */
static const GarageEntry *gdn_owned_entry(const GarageSelectionCommit *event)
{
    for(unsigned i=0;i<shared->view.count;i++)
        if(shared->view.cars[i].model==event->model &&
           auth_equal(shared->view.cars[i].id,event->instance,16))return &shared->view.cars[i];
    return NULL;
}
/* 1 current;0 revoked/expired;-1 mutex temporarily busy. */
static int gdn_token_live(uint64_t now)
{
    if(!shared || !mutex || retired || !gdn_installed || now>=gdn_token.deadline)return 0;
    if(WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0)return -1;
    GarageSelectionCommit event={.serial=gdn_token.serial,.generation=gdn_token.generation,
        .revision=gdn_token.revision,.model=gdn_token.target};
    memcpy(event.session,gdn_token.session,16);memcpy(event.instance,gdn_token.instance,16);
    GarageSelectionCommit *published=&shared->committed;
    int live=published->serial==event.serial && published->generation==event.generation &&
        published->revision==event.revision && published->model==event.model &&
        auth_equal(published->session,event.session,16) && auth_equal(published->instance,event.instance,16) && gdn_owned(&event,now);
    const GarageEntry *owned=live ? gdn_owned_entry(&event):NULL;
    live=owned && owned->paint_kind==gdn_token.paint_kind && owned->paint_index==gdn_token.paint_index;
    ReleaseMutex(mutex);return live;
}
static int gdn_eligible(uintptr_t request,uint32_t donor,uintptr_t *parameters)
{
    uint32_t status=99,group=99,type=99,model=0;unsigned char mode=0;
    if(!request || gdn_q(request)!=gf_image+0x693FD40 ||
       !gdn_read(request+0x50,&status,4) || !gdn_read(request+0x28,&mode,1) ||
       !gdn_read(request+0x2C,&group,4))return 0;
    uintptr_t params=gdn_q(request+0x10);
    if(!params || !gdn_read(params,&model,4) || !gdn_read(params+0x6B4,&type,4) ||
       status || mode!=3 || group || type || model!=donor)return 0;
    *parameters=params;return 1;
}
/* Only the proven local group0 pending vector. A malformed or ambiguous queue
 * cannot pick a request. Arm refuses an already-pending eligible donor load. */
static int gdn_pending(uint32_t donor,uintptr_t *request,uintptr_t *entry)
{
    uintptr_t span[3]={0},again[3]={0},vector=gdn_module+0xC0+0x60;
    *request=*entry=0;
    if(!gdn_read(vector,span,sizeof(span)) || (span[0]|span[1]|span[2])&7 ||
       span[1]<span[0] || span[2]<span[1] || span[2]-span[0]>64*8 || span[1]-span[0]>32*8 ||
       (!span[0] && (span[1] || span[2])))return -1;
    unsigned found=0;
    for(uintptr_t at=span[0];at<span[1];at+=8) {
        uintptr_t candidate=gdn_q(at),parameters=0;
        if(gdn_eligible(candidate,donor,&parameters)) {
            if(gdn_q(at)!=candidate)return -1;
            *request=candidate;*entry=at;if(++found>1)return -1;
        }
    }
    if(!gdn_read(vector,again,sizeof(again)) || memcmp(span,again,sizeof(span)))return -1;
    return found ? 1:0;
}
static void gdn_finish(LONG status,unsigned error)
{
    gdn_error=error;
    if(status!=GDN_DELIVERED)gdn_failed_target=gdn_token.target;
    InterlockedExchange(&gdn_status,status);
}
static void gdn_free_parameters(void *parameters)
{
    ((SpDestroy)(GARAGE_FILTER_ADDRESS(0x2987B10)))(parameters);
    ((SpFree)(GARAGE_FILTER_ADDRESS(0x42E0D0)))(parameters,0x6E0);
}
static int gdn_name_matches(uintptr_t string,const char *expected)
{
    uint64_t length=0,capacity=0;char name[64];unsigned wanted=0;
    while(wanted<64 && expected[wanted])++wanted;
    if(!wanted || wanted==64 || !gdn_read(string+16,&length,8) || !gdn_read(string+24,&capacity,8) ||
       length!=wanted || capacity<length || capacity>1024)return 0;
    uintptr_t text=capacity<=15 ? string:gdn_q(string);
    return gdn_read(text,name,wanted) && !memcmp(name,expected,wanted);
}
static unsigned gdn_replace(uintptr_t request,uintptr_t entry)
{
    GarageDeliveryWorkspace *work=gdn_workspace;uintptr_t source=0;
    if(!work || !gdn_component_matches() || !gdn_prepare_api() || gdn_q(entry)!=request ||
       !gdn_eligible(request,gdn_token.donor,&source) || !gdn_read(source,work->original,sizeof(work->original)))return GDN_ERROR_DESCRIPTOR;
    void *copy=((SpAlloc)(GARAGE_FILTER_ADDRESS(0x42E0B0)))(0x6E0);if(!copy)return GDN_ERROR_ALLOCATION;
    ((SpCopy)(GARAGE_FILTER_ADDRESS(0x29849E0)))(copy,(void *)source);
    memcpy(work->before,copy,sizeof(work->before));memset(&work->command,0,sizeof(work->command));
    work->command.requested_car_id=gdn_token.target;work->command.remote_api=&gdn_api;
    work->command.allocate=(SpAlloc)(GARAGE_FILTER_ADDRESS(0x42E0B0));
    int prepared=spawn_prepare_remote(&work->command,copy);
    if(prepared) { gdn_free_parameters(copy);return 100+(unsigned)prepared; }
    if(!gpn_apply(copy,gdn_token.target,gdn_token.paint_kind,gdn_token.paint_index)) {
        gdn_free_parameters(copy);return GDN_ERROR_PAINT;
    }
    uintptr_t resource=gdn_q((uintptr_t)copy+0x298);uint32_t resource_model=0;
    int valid=resource && gdn_read(resource+0x8C,&resource_model,4) && resource_model==gdn_token.target &&
        gdn_q(resource)==gf_image+0x6F91918 && !gdn_q((uintptr_t)copy+0x290) &&
        *(uint32_t *)copy==gdn_token.target && !*(uint32_t *)((char *)copy+0x6B4) &&
        gdn_name_matches((uintptr_t)copy+0x310,work->command.resolved_model) &&
        gdn_name_matches((uintptr_t)copy+0x330,work->command.resolved_model) &&
        gdn_read(source,work->after,sizeof(work->after)) && !memcmp(work->original,work->after,sizeof(work->original)) &&
        !memcmp((char *)copy+0x2E8,work->before+0x2E8,0x310-0x2E8) &&
        !memcmp((char *)copy+0x350,work->before+0x350,0x6E0-0x350);
    uintptr_t current=0;
    if(!valid || !gdn_component_matches() || gdn_token_live(GetTickCount64())!=1 ||
       gdn_q(entry)!=request || !gdn_eligible(request,gdn_token.donor,&current) || current!=source) {
        gdn_free_parameters(copy);return GDN_ERROR_DESCRIPTOR;
    }
    if(InterlockedCompareExchangePointer((void *volatile *)(request+0x10),copy,(void *)source)!=(void *)source) {
        gdn_free_parameters(copy);return GDN_ERROR_REPLACED;
    }
    /* The request owns its independent descriptor. Transfer the prepared copy,
     * then run the ordinary destructor/free for the replaced descriptor. */
    gdn_free_parameters((void *)source);gdn_delivered_target=gdn_token.target;
    /* A reconnect hint records only a successful descriptor transfer. A later
     * failed/armed load cannot replace this exact delivered appearance. */
    gdn_delivered_token=gdn_token;return GDN_ERROR_NONE;
}
static void gdn_update(void *self,float dt)
{
    InterlockedIncrement(&gdn_inflight);InterlockedIncrement64((volatile LONG64 *)&gdn_updates);
    if(gdn_installed && (uintptr_t)self==gdn_module && gdn_status==GDN_ARMED) {
        uint64_t now=GetTickCount64();
        if(GetCurrentThreadId()!=gdn_owner())gdn_finish(GDN_CANCELLED,GDN_ERROR_CONTEXT);
        else if(now>=gdn_token.deadline)gdn_finish(GDN_FAILED,GDN_ERROR_DEADLINE);
        else if(!gdn_component_matches())gdn_finish(GDN_CANCELLED,GDN_ERROR_COMPONENT);
        else {
            int current=gdn_token_live(now);
            if(!current)gdn_finish(GDN_CANCELLED,GDN_ERROR_AUTH);
            else if(current==1) {
                uintptr_t request=0,entry=0;int match=gdn_pending(gdn_token.donor,&request,&entry);
                if(match<0)gdn_finish(GDN_FAILED,GDN_ERROR_QUEUE);
                else if(match==1 && InterlockedCompareExchange(&gdn_status,GDN_CLAIMED,GDN_ARMED)==GDN_ARMED) {
                    gdn_consumed_serial=gdn_token.serial;uintptr_t table=gdn_q(request);
                    if(gdn_q(table+0x10)!=gf_image+0x8A8690 || gdn_q(table+0x18)!=gf_image+0x8A3540)
                        gdn_finish(GDN_FAILED,GDN_ERROR_LIFETIME);
                    else {
                        ((void (*)(void *))(GARAGE_FILTER_ADDRESS(0x8A8690)))((void *)request);
                        unsigned error=gdn_replace(request,entry);
                        ((void (*)(void *))(GARAGE_FILTER_ADDRESS(0x8A3540)))((void *)request);
                        gdn_finish(error ? GDN_FAILED:GDN_DELIVERED,error);
                    }
                }
            }
        }
    }
    /* Including unrelated, mismatching, expired, failed and nested updates. */
    ((void (*)(void *,float))(GARAGE_FILTER_ADDRESS(0x19E0D30)))(self,dt);
    InterlockedDecrement(&gdn_inflight);
}
static int gdn_retire(void)
{
    if(!gf_context())return 0;
    if(gdn_status==GDN_ARMED)gdn_finish(GDN_CANCELLED,GDN_ERROR_AUTH);
    if(gdn_inflight || gdn_status==GDN_CLAIMED)return 0;
    if(gdn_installed) {
        void *previous=InterlockedCompareExchangePointer((void *volatile *)gdn_module,
            (void *)(gf_image+0x693C1B8),gdn_private_vt+1);
        if((previous!=gdn_private_vt+1 && previous!=(void *)(gf_image+0x693C1B8)) ||
           gdn_q(gdn_module)!=gf_image+0x693C1B8) { gdn_error=GDN_ERROR_LIFETIME;return 0; }
        gdn_installed=0;
    }
    gdn_release();gdn_module=gdn_control=0;
    if(gdn_workspace)HeapFree(GetProcessHeap(),0,gdn_workspace);gdn_workspace=NULL;return 1;
}
static int gdn_idle(void)
{ return !gdn_installed && !gdn_held && !gdn_inflight && gdn_status!=GDN_CLAIMED; }
static int gdn_tick(int live)
{
    if(!gf_context())return 0;
    if(!live || retired)return gdn_retire();
    if(gdn_installed) {
        if(gdn_component_matches())return 1;
        if(!gdn_retire())return 0;
    }
    if((!gdn_guarded && !gdn_guard()) || !gdn_prepare_api()) { gdn_error=GDN_ERROR_GUARD;return 0; }
    uintptr_t module=0,control=0;uint32_t index=0;
    if(!gdn_locate(&module,&control,&index) || !gdn_hold(control)) { gdn_error=GDN_ERROR_COMPONENT;return 0; }
    gdn_module=module;gdn_control=control;gdn_index=index;gdn_held=1;
    uintptr_t again=0,block=0;uint32_t check=0;
    if(!gdn_locate(&again,&block,&check) || again!=module || block!=control || check!=index) {
        gdn_release();gdn_module=gdn_control=0;gdn_error=GDN_ERROR_COMPONENT;return 0;
    }
    gdn_workspace=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gdn_workspace));
    if(!gdn_workspace) { gdn_release();gdn_module=gdn_control=0;gdn_error=GDN_ERROR_ALLOCATION;return 0; }
    MemoryBarrier();
    if(InterlockedCompareExchangePointer((void *volatile *)module,gdn_private_vt+1,
          (void *)(gf_image+0x693C1B8))!=(void *)(gf_image+0x693C1B8)) {
        gdn_release();gdn_module=gdn_control=0;HeapFree(GetProcessHeap(),0,gdn_workspace);gdn_workspace=NULL;
        gdn_error=GDN_ERROR_LIFETIME;return 0;
    }
    gdn_installed=1;gdn_error=GDN_ERROR_NONE;return 1;
}
static int gdn_refuse(const GarageSelectionCommit *event,unsigned error)
{
    if(event && event->model && event->model<=1000000)gdn_failed_target=event->model;
    gdn_error=error;return 0;
}
/* Caller holds producer mutex, is the serialized UI owner, and has validated
 * the exact native popup action/retained server row. Publish *event next. */
static int gdn_arm(const GarageSelectionCommit *event,uint32_t donor,uint64_t now)
{
    if(!gf_context() || !event || !event->serial || event->serial<=gdn_seen_serial || !event->model ||
       event->model>1000000 || !donor || donor>1000000 || donor==event->model || !auth_nonzero(event->instance,16) ||
       !gdn_owned(event,now) || event->revision!=shared->view.revision)return gdn_refuse(event,GDN_ERROR_AUTH);
    if(!gdn_installed || !gdn_held || gdn_inflight || gdn_status==GDN_CLAIMED ||
       !gdn_component_matches())return gdn_refuse(event,GDN_ERROR_COMPONENT);
    if(now>UINT64_MAX-5000 || shared->account.updated>UINT64_MAX-ACCOUNT_VIEW_TTL)
        return gdn_refuse(event,GDN_ERROR_DEADLINE);
    uintptr_t request=0,entry=0;
    if(gdn_pending(donor,&request,&entry)!=0)return gdn_refuse(event,GDN_ERROR_QUEUE);
    uint64_t deadline=shared->account.updated+ACCOUNT_VIEW_TTL;
    if(shared->view.deadline<deadline)deadline=shared->view.deadline;
    if(now+5000<deadline)deadline=now+5000;if(now>=deadline)return gdn_refuse(event,GDN_ERROR_DEADLINE);
    GarageDeliveryToken token={.serial=event->serial,.generation=event->generation,.revision=event->revision,
        .deadline=deadline,.target=event->model,.donor=donor};
    const GarageEntry *owned=gdn_owned_entry(event);
    if(!owned)return gdn_refuse(event,GDN_ERROR_AUTH);
    token.paint_kind=owned->paint_kind;token.paint_index=owned->paint_index;
    memcpy(token.session,event->session,16);memcpy(token.instance,event->instance,16);
    /* Only an unclaimed token may be superseded by a NEW explicit intent. */
    gdn_token=token;gdn_seen_serial=event->serial;gdn_failed_target=0;gdn_error=GDN_ERROR_NONE;
    MemoryBarrier();InterlockedExchange(&gdn_status,GDN_ARMED);return 1;
}
