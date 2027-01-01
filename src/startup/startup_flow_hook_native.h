#pragma once
/* RETIRED EXPERIMENT: passive Update interposition exited the game.
 * Not included in the current build; startup_flow_dispatch_native.h replaces it.
 * Scoped Splash Update hook. Parent verifies image identity and owns the fresh
 * launcher lease. Only the actual native UI Update callback may advance flow.
 * Callbacks/static storage stay resident after pointer restoration. */
#include <windows.h>
#include <stdint.h>
#include <limits.h>
#include "startup_flow_native.h"
typedef struct {
    int (*live)(void);    /* Nonblocking current launcher lease. */
    int (*context)(void); /* Nonblocking native UI context validation. */
    void (*publish)(const StartupFlowState *);
} StartupFlowHookCallbacks;
static struct {
    uintptr_t image;
    StartupFlowHookCallbacks callbacks;
    StartupFlowState flow;
    volatile LONG active,entered,retired,installed,error,mutation;
    DWORD protection;
    volatile LONG protection_pending;
} sfh;
/* Hook errors:1 invalid install,2 native contract,3 pointer page protection,
 * 4 VirtualProtect RW,5 unexpected slot,6 protection restore,7 receiver refs. */
static void startup_flow_hook_update(void *page);
static int startup_flow_hook_idle(void)
{return InterlockedCompareExchange(&sfh.active,0,0)==0;}
static uint32_t startup_flow_hook_error(void)
{return (uint32_t)InterlockedCompareExchange(&sfh.error,0,0);}
static uint32_t startup_flow_hook_active(void)
{return (uint32_t)InterlockedCompareExchange(&sfh.active,0,0);}
static int sfh_ref_writable(uintptr_t at)
{
    MEMORY_BASIC_INFORMATION info;
    return at>=0x10000 && !(at&3) && VirtualQuery((void *)at,&info,sizeof(info)) &&
        info.State==MEM_COMMIT && (info.Protect==PAGE_READWRITE || info.Protect==PAGE_WRITECOPY) &&
        at>=(uintptr_t)info.BaseAddress && at-(uintptr_t)info.BaseAddress<=info.RegionSize &&
        info.RegionSize-(at-(uintptr_t)info.BaseAddress)>=4;
}
static int sfh_receiver(void *receiver,int retain)
{
    uintptr_t page=(uintptr_t)receiver,type=0;uint32_t refs=0;
    if(!startup_flow_q(page,&type) || type!=sfh.image+0x713E160 ||
       !sfh_ref_writable(page+8) || !startup_flow_u(page+8,&refs) || !refs || refs>=INT32_MAX)return 0;
    if(retain)++*(volatile uint32_t *)(page+8);
    return 1;
}
static void sfh_release(void *receiver)
{
    /* Exact526381C conversion ABI: --DWORD(page+8);441840(page) if zero.
     * A local strong reference guarantees this field until native release. */
    volatile uint32_t *refs=(volatile uint32_t *)((unsigned char *)receiver+8);
    if(!--*refs)((void (*)(void *))(sfh.image+0x441840))(receiver);
}
static int sfh_guard(uintptr_t image)
{
    static const unsigned char update[16]={0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c};
    static const unsigned char refs[36]={0x48,0x85,0xdb,0x74,0x03,0xff,0x43,0x08,0xc7,0x44,0x24,0x20,0x1c,0,0,0,
        0x48,0x85,0xdb,0x74,0x0f,0x83,0x6b,0x08,0x01,0x75,0x09,0x48,0x8b,0xcb,0xe8,0x06,0xe0,0x1d,0xfb,0x90};
    /*441840 consumes RCX only: its helper3C65140 clears page+18 without
     * reading incoming RDX, then441840 supplies its own EDX=1 to VT0. */
    static const unsigned char release[44]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x03,
        0x48,0x85,0xdb,0x74,0x13,0x48,0x8b,0x03,0xba,0x01,0,0,0,0x48,0x8b,0xcb,0x48,0x83,0xc4,0x20,
        0x5b,0x48,0xff,0x20,0x48,0x83,0xc4,0x20,0x5b,0xc3};
    unsigned char bytes[44];uintptr_t slot=0;
    return startup_flow_read(image+0x5250D80,bytes,sizeof(update)) && !memcmp(bytes,update,sizeof(update)) &&
        startup_flow_read(image+0x5263817,bytes,sizeof(refs)) && !memcmp(bytes,refs,sizeof(refs)) &&
        startup_flow_read(image+0x441840,bytes,sizeof(release)) && !memcmp(bytes,release,sizeof(release)) &&
        startup_flow_q(image+0x713E160+0x4B8,&slot) && slot==image+0x5250D80;
}
/* Returns one only for the expected CAS and a successful protection restore.
 * A failed restore remains recorded for retirement retries, never hidden. */
static int sfh_exchange(void *expected,void *replacement)
{
    if(InterlockedCompareExchange(&sfh.mutation,1,0))return 0;
    int ok=0;uintptr_t slot=sfh.image+0x713E160+0x4B8;DWORD old=0,ignored=0;
    if(sfh.protection_pending) {
        if(!VirtualProtect((void *)slot,8,sfh.protection,&ignored)) {sfh.retired=1;sfh.error=6;goto done;}
        sfh.protection_pending=0;
    }
    MEMORY_BASIC_INFORMATION info;
    if(!VirtualQuery((void *)slot,&info,sizeof(info)) || info.State!=MEM_COMMIT ||
       info.Type!=MEM_IMAGE || (info.Protect!=PAGE_READONLY && info.Protect!=PAGE_READWRITE && info.Protect!=PAGE_WRITECOPY)) {
        sfh.error=3;goto done;
    }
    if(!VirtualProtect((void *)slot,8,PAGE_READWRITE,&old)) {sfh.error=4;goto done;}
    sfh.protection=old;
    void *previous=InterlockedCompareExchangePointer((void *volatile *)slot,replacement,expected);
    if(previous==expected)sfh.installed=replacement==(void *)startup_flow_hook_update;
    if(!VirtualProtect((void *)slot,8,old,&ignored)) {sfh.retired=1;sfh.protection_pending=1;sfh.error=6;goto done;}
    if(previous!=expected) {sfh.error=5;goto done;}
    ok=1;
done:
    InterlockedExchange(&sfh.mutation,0);return ok;
}
static void startup_flow_hook_update(void *page)
{
    void (*native)(void *)=(void (*)(void *))(sfh.image+0x5250D80);
    InterlockedIncrement(&sfh.active);
    /* Even a late copied callback must preserve native Update. Recursive or
     * concurrent callbacks forward without actions or nested publication. */
    if(InterlockedCompareExchange(&sfh.entered,1,0)) {
        native(page);InterlockedDecrement(&sfh.active);return;
    }
    int retained=0;
    if(!sfh.retired && sfh.callbacks.context && sfh.callbacks.context() &&
       sfh.callbacks.live && sfh.callbacks.live()) {
        retained=sfh_receiver(page,1);
        if(!retained)InterlockedExchange(&sfh.error,7);
    }
    native(page);
    if(retained) {
        uint32_t active=0;
        if(!sfh.retired && sfh.callbacks.context() && sfh.callbacks.live() &&
           sfh_receiver(page,0) && startup_flow_byte((uintptr_t)page+0x3E1,&active) && active) {
            (void)startup_flow_tick(sfh.image,page,1,&sfh.flow,sfh.callbacks.publish,NULL);
            if(sfh.callbacks.publish)sfh.callbacks.publish(&sfh.flow);
        }
        sfh_release(page); /* No receiver access after this release. */
    }
    InterlockedExchange(&sfh.entered,0);InterlockedDecrement(&sfh.active);
}
static int startup_flow_hook_install(uintptr_t image,const StartupFlowHookCallbacks *callbacks)
{
    if(!image || !callbacks || !callbacks->live || !callbacks->context || !callbacks->publish || sfh.retired ||
       (sfh.image && sfh.image!=image)) {sfh.error=1;return 0;}
    if(sfh.installed)return !sfh.protection_pending;
    if(!startup_flow_hook_idle() || !sfh_guard(image)) {sfh.error=2;return 0;}
    sfh.image=image;sfh.callbacks=*callbacks;
    HMODULE module=NULL;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        (const WCHAR *)(uintptr_t)startup_flow_hook_update,&module)) {sfh.error=1;return 0;}
    sfh.error=0;
    return sfh_exchange((void *)(image+0x5250D80),(void *)startup_flow_hook_update);
}
static int startup_flow_hook_retire(void)
{
    InterlockedExchange(&sfh.retired,1);
    if(!sfh.image)return startup_flow_hook_idle();
    uintptr_t slot=0;
    if(!startup_flow_q(sfh.image+0x713E160+0x4B8,&slot)) {sfh.error=5;return 0;}
    if(slot==(uintptr_t)startup_flow_hook_update) {
        if(!sfh_exchange((void *)startup_flow_hook_update,(void *)(sfh.image+0x5250D80)))return 0;
    } else if(slot!=sfh.image+0x5250D80) {sfh.error=5;return 0;}
    else {
        sfh.installed=0;
        if(sfh.protection_pending) {
            if(!sfh_exchange((void *)(sfh.image+0x5250D80),(void *)(sfh.image+0x5250D80)))return 0;
        }
    }
    return !sfh.protection_pending && startup_flow_hook_idle();
}
