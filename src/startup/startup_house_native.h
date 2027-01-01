#pragma once
/* Experimental, unused until explicitly integrated by the startup producer.
 * Parent verifies the exact supported image and limits live() to this launch's
 * accepted, existing-profile Continue -> world-loading handoff. No worker calls
 * into native state code, synthetic input, profile writes, or travel-marker
 * writes. The natural FestivalSite state callback owns the execution context. */
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>

typedef struct {
    uint32_t calls,applied,restored,error;
    uint64_t module;
    uint32_t gate_before,gate_after,owner_thread,reentered;
    uint32_t custom_boot,boot_entity_length,online,selector_ready,step;
} StartupHouseDiagnostics;
typedef struct {
    /* Require exactly1 only after this launch's normal profile initialization
     * and Continue acceptance. A generic connection/session lease is too broad. */
    int (*live)(void);
    void (*publish)(const StartupHouseDiagnostics *);
} StartupHouseCallbacks;
typedef struct {uintptr_t object,control;} StartupHousePair;
static struct {
    uintptr_t image;
    StartupHouseCallbacks callbacks;
    StartupHouseDiagnostics diagnostic;
    volatile LONG active,entered,retired,installed,error,mutation,applied,attempted,reentered;
    DWORD protection;
    volatile LONG protection_pending;
} shn;
/* Errors1 install,2 native contract,3 pointer page,4 protect RW,5 foreign slot,
 * 6 protection restore,7 ambient context/pair,8 profile/boot guard,9 gate restore,
 * 10 shared-pair release contract. Guard refusals always run native evaluation. */
static void startup_house_eval(void *state);
static int shn_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) &&
        bytes<=UINT64_C(0x800000000000)-at &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static int shn_q(uintptr_t at,uintptr_t *out)
{return shn_read(at,out,8);}
static int shn_writable(uintptr_t at,SIZE_T bytes)
{
    MEMORY_BASIC_INFORMATION m;
    return at>=0x10000 && bytes && at<=UINTPTR_MAX-bytes &&
        VirtualQuery((void *)at,&m,sizeof(m)) && m.State==MEM_COMMIT &&
        (m.Protect==PAGE_READWRITE || m.Protect==PAGE_WRITECOPY) &&
        at>=(uintptr_t)m.BaseAddress && at-(uintptr_t)m.BaseAddress<=m.RegionSize &&
        bytes<=m.RegionSize-(at-(uintptr_t)m.BaseAddress);
}
static int shn_native_pointer(uintptr_t p)
{return p>=shn.image+0x1000 && p<shn.image+0x639B000;}
static int shn_bytes(uintptr_t rva,const unsigned char *expected,SIZE_T bytes)
{
    unsigned char observed[64];
    return bytes<=sizeof(observed) && shn_read(shn.image+rva,observed,bytes) &&
        !memcmp(observed,expected,bytes);
}
static int shn_control_valid(uintptr_t control)
{
    uintptr_t vt=0,dispose=0,destroy=0;uint32_t counts[2];
    return control && !(control&3) &&
        shn_writable(control+8,8) && shn_read(control+8,counts,8) &&
        counts[0]>0 && counts[0]<INT32_MAX && counts[1]>0 && counts[1]<INT32_MAX &&
        shn_q(control,&vt) && vt>=shn.image+0x639B000 && vt<shn.image+0xB3C0000 &&
        shn_q(vt,&dispose) && shn_q(vt+8,&destroy) &&
        shn_native_pointer(dispose) && shn_native_pointer(destroy);
}
static int shn_pair_valid(const StartupHousePair *p)
{return p->object && shn_control_valid(p->control);}
static int shn_pair_release(StartupHousePair *p)
{
    if(!p->control) {p->object=0;return 1;}
    if(!shn_control_valid(p->control))return 0;
    uintptr_t control=p->control,vt=0,dispose=0,destroy=0;
    shn_q(control,&vt);shn_q(vt,&dispose);shn_q(vt+8,&destroy);
    p->object=0;p->control=0;
    /* Original482A50D..567/589..5B7: strong--, VT0 on last strong,
     * weak--, VT8 on last weak. Do not access after native destruction. */
    if(InterlockedExchangeAdd((volatile LONG *)(control+8),-1)==1) {
        ((void (*)(void *))dispose)((void *)control);
        if(InterlockedExchangeAdd((volatile LONG *)(control+12),-1)==1)
            ((void (*)(void *))destroy)((void *)control);
    }
    return 1;
}
static int shn_contract(void)
{
    static const unsigned char state[32]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x50,0x48,
        0x8b,0xf1,0xba,0x02,0,0,0,0xe8,0x74,0x45,0xc0,0xfb,0x48,0x8b,0xce,0xe8};
    static const unsigned char noop[3]={0xc2,0,0};
    static const unsigned char ambient[5]={0xe9,0x7b,0x77,0,0};
    static const unsigned char tls[33]={0x8b,0x0d,0x8a,0x1e,0xbf,0x06,0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0,0xba,0x20,
        0x02,0,0,0x48,0x8b,0x04,0xc8,0x48,0x8b,0x04,0x10,0x48,0x8b,0x40,0x28,0xc3};
    static const unsigned char owner[49]={0x48,0x83,0xec,0x18,0x33,0xc0,0x48,0x89,0x02,0x48,0x89,0x42,0x08,0x48,0x8b,
        0x41,0x18,0x48,0x85,0xc0,0x74,0x04,0xf0,0xff,0x40,0x08,0x48,0x8b,0x41,0x10,0x48,0x89,0x02,0x48,0x8b,
        0x41,0x18,0x48,0x89,0x42,0x08,0x48,0x8b,0xc2,0x48,0x83,0xc4,0x18,0xc3};
    static const unsigned char context[34]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0xda,0xe8,0xe2,0x74,0x05,0,0x48,
        0x8b,0xd3,0x48,0x8b,0xc8,0xe8,0x07,0xe7,0xfe,0xff,0x48,0x8b,0xc3,0x48,0x83,0xc4,0x30,0x5b,0xc3};
    static const unsigned char module[32]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xda,0x48,0x8b,
        0xf9,0x44,0x8b,0x05,0x59,0x44,0x3a,0x06,0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0};
    static const unsigned char setter[7]={0x88,0x91,0xc0,0,0,0,0xc3};
    return shn_bytes(0x482A4B0,state,sizeof(state)) && shn_bytes(0x42EA40,noop,sizeof(noop)) &&
        shn_bytes(0x3FDC830,ambient,sizeof(ambient)) && shn_bytes(0x3FE3FB0,tls,sizeof(tls)) &&
        shn_bytes(0xA36A80,owner,sizeof(owner)) && shn_bytes(0x4034970,context,sizeof(context)) &&
        shn_bytes(0x48319D0,module,sizeof(module)) && shn_bytes(0x1C5C1F0,setter,sizeof(setter));
}
static int shn_ambient(uintptr_t *context)
{
    uintptr_t slots=0,data=0,frame=0;uint32_t index=0;
    if(!shn_read(shn.image+0xABD5E40,&index,4) || index>4095)return 0;
    __asm__ volatile("movq %%gs:0x58,%0":"=r"(slots));
    return shn_q(slots+(uintptr_t)index*8,&data) && shn_q(data+0x220,&frame) &&
        shn_q(frame+0x28,context) && *context>=0x10000;
}
static int shn_module_guards(const StartupHousePair *module)
{
    uintptr_t type=0,chars=0,selector[2],online=0,selector_type=0;uint64_t length=0,capacity=0;
    int32_t custom=0;unsigned char gate=0,network=0,first=0;uint32_t refs=0;
    uintptr_t m=module->object;
    if(!shn_pair_valid(module) || !shn_q(m,&type) || type!=shn.image+0x69AA988 ||
       !shn_writable(m+0xC0,1) || !shn_read(m+0xC0,&gate,1) || gate!=1 ||
       !shn_read(m+0xD8,&length,8) || !shn_read(m+0xE0,&capacity,8) || length ||
       capacity<15 || capacity>1048576 || !shn_read(m+0x164,&custom,4) || custom!=-1 ||
       !shn_q(shn.image+0xA7CCE40,&online) || !online || !shn_read(online+8,&network,1) || network ||
       !shn_read(m+0x188,selector,16) || !selector[0] || !selector[1] ||
       !shn_read(selector[1]+8,&refs,4) || !refs || refs>=INT32_MAX ||
       !shn_q(selector[0],&selector_type) || selector_type!=shn.image+0x6A0E460)return 0;
    chars=m+0xC8;
    if(capacity>15 && !shn_q(chars,&chars))return 0;
    if(!shn_read(chars,&first,1) || first)return 0;
    shn.diagnostic.module=m;shn.diagnostic.gate_before=gate;
    shn.diagnostic.custom_boot=(uint32_t)custom;shn.diagnostic.boot_entity_length=(uint32_t)length;
    shn.diagnostic.online=network;shn.diagnostic.selector_ready=1;
    return 1;
}
static int shn_get_module(void *state,StartupHousePair *owner,StartupHousePair *context,StartupHousePair *module)
{
    uintptr_t type=0,ambient=0;
    shn.diagnostic.step=1;
    if(!shn_q((uintptr_t)state,&type) || type!=shn.image+0x6F454E0 ||
       !shn_contract() || !shn_ambient(&ambient))return 0;
    uintptr_t native_context=(uintptr_t)((void *(*)(void *))(shn.image+0x3FDC830))(state);
    if(native_context!=ambient)return 0;
    shn.diagnostic.step=2;
    ((void *(*)(void *,StartupHousePair *))(shn.image+0xA36A80))((void *)ambient,owner);
    if(!shn_pair_valid(owner))return 0;
    shn.diagnostic.step=3;
    ((void *(*)(void *,StartupHousePair *))(shn.image+0x4034970))((void *)owner->object,context);
    if(!shn_pair_valid(context))return 0;
    shn.diagnostic.step=4;
    ((void *(*)(void *,StartupHousePair *))(shn.image+0x48319D0))((void *)context->object,module);
    shn.diagnostic.module=module->object;
    return shn_pair_valid(module);
}
static int startup_house_hook_idle(void)
{return InterlockedCompareExchange(&shn.active,0,0)==0;}
static uint32_t startup_house_hook_error(void)
{return (uint32_t)InterlockedCompareExchange(&shn.error,0,0);}
static uint32_t startup_house_hook_active(void)
{return (uint32_t)InterlockedCompareExchange(&shn.active,0,0);}
static void shn_publish(void)
{
    shn.diagnostic.error=(uint32_t)InterlockedCompareExchange(&shn.error,0,0);
    shn.diagnostic.reentered=(uint32_t)InterlockedCompareExchange(&shn.reentered,0,0);
    if(shn.callbacks.publish)shn.callbacks.publish(&shn.diagnostic);
}
static void startup_house_eval(void *state)
{
    void (*native)(void *)=(void (*)(void *))(shn.image+0x482A4B0);
    InterlockedIncrement(&shn.active);
    if(InterlockedCompareExchange(&shn.entered,1,0)) {
        /* Forward all native work even for a cached/reentrant callback. */
        InterlockedIncrement(&shn.reentered);
        native(state);InterlockedDecrement(&shn.active);return;
    }
    StartupHousePair owner={0},context={0},module={0};int changed=0;
    ++shn.diagnostic.calls;
    if(!shn.retired && !shn.applied && shn.callbacks.live && shn.callbacks.live()==1 &&
       InterlockedCompareExchange(&shn.attempted,1,0)==0) {
        if(!shn_get_module(state,&owner,&context,&module))shn.error=7;
        else if(!shn_module_guards(&module)) {shn.diagnostic.step=5;shn.error=8;}
        else if(shn.callbacks.live()==1 && !shn.retired) {
            shn.diagnostic.step=6;
            ((void (*)(void *,unsigned char))(shn.image+0x1C5C1F0))((void *)module.object,0);
            /* The verified setter wrote the gate if it returned. Cleanup is
             * mandatory even if the optional readback cannot be sampled. */
            changed=1;shn.applied=1;shn.diagnostic.owner_thread=GetCurrentThreadId();
            unsigned char after=1;
            if(shn_read(module.object+0xC0,&after,1) && !after) {
                shn.diagnostic.applied=1;shn.error=0;
            } else shn.error=9;
        }
    }
    /* The native state still acquires its own pairs, evaluates the real false
     * gate and dispatches its own existing output. No fabricated state event. */
    native(state);
    if(changed) {
        unsigned char gate=0xff;
        /* Owned module stays alive across the original evaluator and this
         * exact native setter. Restore on lease expiry as well as success. */
        ((void (*)(void *,unsigned char))(shn.image+0x1C5C1F0))((void *)module.object,1);
        if(shn_read(module.object+0xC0,&gate,1) && gate==1)shn.diagnostic.restored=1;
        shn.diagnostic.gate_after=gate;
        if(!shn.diagnostic.restored)shn.error=9;
    }
    if(!shn_pair_release(&module))shn.error=10;
    if(!shn_pair_release(&context))shn.error=10;
    if(!shn_pair_release(&owner))shn.error=10;
    shn_publish();
    InterlockedExchange(&shn.entered,0);InterlockedDecrement(&shn.active);
}
static int shn_exchange(void *expected,void *replacement)
{
    if(InterlockedCompareExchange(&shn.mutation,1,0))return 0;
    int ok=0;uintptr_t slot=shn.image+0x6F454E0+0x20;DWORD old=0,ignored=0;
    if(shn.protection_pending) {
        if(!VirtualProtect((void *)slot,8,shn.protection,&ignored)) {shn.retired=1;shn.error=6;goto done;}
        shn.protection_pending=0;
    }
    MEMORY_BASIC_INFORMATION m;
    if(!VirtualQuery((void *)slot,&m,sizeof(m)) || m.State!=MEM_COMMIT || m.Type!=MEM_IMAGE ||
       (m.Protect!=PAGE_READONLY && m.Protect!=PAGE_READWRITE && m.Protect!=PAGE_WRITECOPY)) {shn.error=3;goto done;}
    if(!VirtualProtect((void *)slot,8,PAGE_READWRITE,&old)) {shn.error=4;goto done;}
    shn.protection=old;
    void *prior=InterlockedCompareExchangePointer((void *volatile *)slot,replacement,expected);
    if(prior==expected)shn.installed=replacement==(void *)startup_house_eval;
    if(!VirtualProtect((void *)slot,8,old,&ignored)) {shn.retired=1;shn.protection_pending=1;shn.error=6;goto done;}
    if(prior!=expected) {shn.error=5;goto done;}
    ok=1;
done:
    InterlockedExchange(&shn.mutation,0);return ok;
}
static int startup_house_hook_install(uintptr_t image,const StartupHouseCallbacks *callbacks)
{
    uintptr_t slot=0;
    if(!image || !callbacks || !callbacks->live || !callbacks->publish || shn.retired ||
       (shn.image && shn.image!=image)) {shn.error=1;return 0;}
    if(shn.installed)return !shn.protection_pending;
    if(!startup_house_hook_idle()) {shn.error=1;return 0;}
    shn.image=image;
    if(!shn_contract() || !shn_q(image+0x6F454E0+0x20,&slot) || slot!=image+0x482A4B0) {shn.error=2;return 0;}
    shn.callbacks=*callbacks;
    HMODULE pinned=NULL;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        (const WCHAR *)(uintptr_t)startup_house_eval,&pinned)) {shn.error=1;return 0;}
    shn.error=0;
    return shn_exchange((void *)(image+0x482A4B0),(void *)startup_house_eval);
}
static int startup_house_hook_retire(void)
{
    InterlockedExchange(&shn.retired,1);
    if(!shn.image)return startup_house_hook_idle();
    uintptr_t slot=0;
    if(!shn_q(shn.image+0x6F454E0+0x20,&slot)) {shn.error=5;return 0;}
    if(slot==(uintptr_t)startup_house_eval) {
        if(!shn_exchange((void *)startup_house_eval,(void *)(shn.image+0x482A4B0)))return 0;
    } else if(slot!=shn.image+0x482A4B0) {shn.error=5;return 0;}
    else {
        shn.installed=0;
        if(shn.protection_pending && !shn_exchange((void *)slot,(void *)slot))return 0;
    }
    return !shn.protection_pending && startup_house_hook_idle();
}
