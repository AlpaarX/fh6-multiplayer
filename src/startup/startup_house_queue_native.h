#pragma once
/* One-shot runtime boot preference, called only from the proven native UI work
 * queue BEFORE normal Continue. Caller retains Splash and has verified its
 * existing-profile Continue/selection guards and native AVUI context. Parent
 * verifies supported executable identity. No stateTLS220 or vtable mutation.
 * Uses native owned-module getter; never raw-read -> AddRef a context/module. */
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
/* Fixtures substitute only native call targets; production addresses and all
 * memory/ownership guards remain unchanged. */
#ifndef SHQ_NATIVE_ADDRESS
#define SHQ_NATIVE_ADDRESS(image,rva) ((image)+(rva))
#endif
typedef struct {
    uint32_t attempted,applied,error,step;
    uint64_t service,module,control;
    uint32_t thread,gate_before,gate_after,released,prepared,selector_ready,already_false;
} StartupHouseQueueState;
typedef struct {uintptr_t object,control;} StartupHouseQueuePair;
/* Errors:1 wrong callback/thread/page,2 service ownership,3 native heads,
 * 4 owned getter,5 ordinary boot guards,6 expired lease/context,
 * 7 setter readback,8 release contract. Return1=preference prepared/released (possibly already false),
 * 0=untouched guarded fallback. All addresses are diagnostics, not owned refs. */
static int shq_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=UINT64_C(0x800000000000)-at &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static int shq_q(uintptr_t at,uintptr_t *out)
{return shq_read(at,out,8);}
static int shq_writable(uintptr_t at,SIZE_T bytes)
{
    MEMORY_BASIC_INFORMATION m;
    return at>=0x10000 && bytes && at<=UINTPTR_MAX-bytes && VirtualQuery((void *)at,&m,sizeof(m)) &&
        m.State==MEM_COMMIT && (m.Protect==PAGE_READWRITE || m.Protect==PAGE_WRITECOPY) &&
        at>=(uintptr_t)m.BaseAddress && at-(uintptr_t)m.BaseAddress<=m.RegionSize &&
        bytes<=m.RegionSize-(at-(uintptr_t)m.BaseAddress);
}
static int shq_head(uintptr_t at,const unsigned char *expected,SIZE_T bytes)
{
    unsigned char b[32];
    return bytes<=sizeof(b) && shq_read(at,b,bytes) && !memcmp(b,expected,bytes);
}
static int shq_heads(uintptr_t image)
{
    static const unsigned char getter[32]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xda,0x48,0x8b,
        0xf9,0x44,0x8b,0x05,0x59,0x44,0x3a,0x06,0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0};
    static const unsigned char setter[7]={0x88,0x91,0xc0,0,0,0,0xc3};
    /* Module pair control is the observed native shared object pointer owner.
     * Its VT0 disposes the pointed object; VT8 deletes the control. */
    uintptr_t dispose=0,destroy=0;
    return shq_head(image+0x48319D0,getter,sizeof(getter)) && shq_head(image+0x1C5C1F0,setter,sizeof(setter)) &&
        shq_q(image+0x6A5A6B0,&dispose) && dispose==image+0x6DDEC0 &&
        shq_q(image+0x6A5A6B8,&destroy) && destroy==image+0x41AE50;
}
static int shq_control(uintptr_t control,uintptr_t expected_type)
{
    uintptr_t type=0;uint32_t refs[2];
    return control && !(control&3) && shq_q(control,&type) && type==expected_type &&
        shq_writable(control+8,8) && shq_read(control+8,refs,8) &&
        refs[0] && refs[0]<INT32_MAX && refs[1] && refs[1]<INT32_MAX;
}
static int shq_service(uintptr_t image,void *receiver,uintptr_t *service)
{
    uintptr_t page=(uintptr_t)receiver,type=0,owner=0,owner_control=0,root=0,root_control=0,owned=0;
    uint32_t thread=0,phase=0;unsigned char active=0,ready=0,setup=0,blocked=0;
    /* This source is safe under the SAME owner-queue serialization as the
     * existing account bar traversal. A retained page alone is not a license
     * for a worker to use a raw service/context pointer. */
    if(!shq_read(image+0xA96EEAC,&thread,4) || !thread || thread!=GetCurrentThreadId() ||
       !shq_q(page,&type) || type!=image+0x713E160 ||
       !shq_read(page+0x3E1,&active,1) || active!=1 ||
       !shq_read(page+0x514,&ready,1) || ready!=1 ||
       !shq_read(page+0x4F8,&phase,4) || phase!=5 ||
       !shq_read(page+0x515,&setup,1) || setup ||
       !shq_read(page+0x6A8,&blocked,1) || blocked ||
       !shq_q(page+0x470,&owner) || !shq_q(page+0x478,&owner_control) || owner!=owner_control+0x10 ||
       !shq_q(owner,&type) || type!=image+0x6C16B58 ||
       !shq_control(owner_control,image+0x6C174B0) || !shq_q(owner+8,&owned))return 0;
    if(!shq_q(image+0xA882A18,&root) || !shq_q(root,&type) || type!=image+0x6A59958 ||
       !shq_q(root+8,service) || *service!=owned || !shq_q(*service,&type) || type!=image+0x6E100A0 ||
       !shq_q(root+0x10,&root_control) || *service!=root_control+0x10 ||
       !shq_control(root_control,image+0x6A5A5A8))return 0;
    return 1;
}
static int shq_module(uintptr_t image,const StartupHouseQueuePair *pair,StartupHouseQueueState *s)
{
    uintptr_t m=pair->object,type=0,chars=0,selector[2],online=0;
    uint64_t length=0,capacity=0;uint32_t selector_refs=0;int32_t custom=0;
    unsigned char gate=0,network=0,first=0;
    if(!m || !shq_control(pair->control,image+0x6A5A6B0) || !shq_q(m,&type) || type!=image+0x69AA988 ||
       !shq_writable(m+0xC0,1) || !shq_read(m+0xC0,&gate,1) || gate>1 ||
       !shq_read(m+0xD8,&length,8) || length || !shq_read(m+0xE0,&capacity,8) ||
       capacity<15 || capacity>1048576 || !shq_read(m+0x164,&custom,4) || custom!=-1 ||
       !shq_q(image+0xA7CCE40,&online) || !online || !shq_read(online+8,&network,1) || network ||
       !shq_read(m+0x188,selector,16))return 0;
    /* Preference can be set before native selector creation. Never block
     * Continue waiting for something that may initialize during world load.
     * A live selector of an unknown type is still a guarded refusal. */
    s->selector_ready=0;
    if(selector[0] && selector[1]) {
        if(!shq_read(selector[1]+8,&selector_refs,4) || selector_refs>=INT32_MAX)return 0;
        if(selector_refs) {
            if(!shq_q(selector[0],&type) || type!=image+0x6A0E460)return 0;
            s->selector_ready=1;
        }
    }
    chars=m+0xC8;
    if(capacity>15 && !shq_q(chars,&chars))return 0;
    if(!shq_read(chars,&first,1) || first)return 0;
    s->gate_before=gate;return 1;
}
static int shq_release(uintptr_t image,StartupHouseQueuePair *pair)
{
    if(!pair->control) {pair->object=0;return 1;}
    if(!shq_control(pair->control,image+0x6A5A6B0))return 0;
    uintptr_t control=pair->control;pair->object=0;pair->control=0;
    /*48319D0 returns an OWNED pair. Exact native std-control cleanup used by
     * its callers: strong--/VT0; then weak--/VT8. Same UI callback, no worker. */
    if(InterlockedExchangeAdd((volatile LONG *)(control+8),-1)==1) {
        ((void (*)(void *))SHQ_NATIVE_ADDRESS(image,0x6DDEC0))((void *)control);
        if(InterlockedExchangeAdd((volatile LONG *)(control+12),-1)==1)
            ((void (*)(void *))SHQ_NATIVE_ADDRESS(image,0x41AE50))((void *)control);
    }
    return 1;
}
static int startup_house_queue_apply(uintptr_t image,void *retained_page,int (*fresh)(void),StartupHouseQueueState *s)
{
    if(!s || !image || !retained_page || !fresh || fresh()!=1)return 0;
    if(s->attempted)return s->prepared && s->released && !s->error;
    s->attempted=1;s->error=0;s->thread=GetCurrentThreadId();s->step=1;
    s->service=0;s->module=0;s->control=0;s->released=0;s->prepared=0;
    s->gate_before=0xff;s->gate_after=0xff;s->selector_ready=0;s->already_false=0;
    uintptr_t service=0,again=0;
    if(!shq_service(image,retained_page,&service)) {s->attempted=0;s->error=1;return 0;}
    s->service=service;s->step=2;
    if(!shq_heads(image)) {s->attempted=0;s->error=3;return 0;}
    StartupHouseQueuePair pair={0};
    /* This getter handles its own C++TLS420 cold index initialization. It
     * accepts service explicitly, so no ambient game-state TLS220 is needed. */
    ((void *(*)(void *,StartupHouseQueuePair *))SHQ_NATIVE_ADDRESS(image,0x48319D0))((void *)service,&pair);
    s->module=pair.object;s->control=pair.control;s->step=3;
    if(!pair.object || !shq_control(pair.control,image+0x6A5A6B0))s->error=4;
    else if(!shq_module(image,&pair,s))s->error=5;
    else if(fresh()!=1 || !shq_service(image,retained_page,&again) || again!=service)s->error=6;
    else if(!s->gate_before) {
        s->gate_after=0;s->prepared=1;s->already_false=1; /* No setter call. */
    } else {
        ((void (*)(void *,unsigned char))SHQ_NATIVE_ADDRESS(image,0x1C5C1F0))((void *)pair.object,0);
        s->step=4;unsigned char gate=0xff;
        if(shq_read(pair.object+0xC0,&gate,1) && !gate) {s->applied=1;s->prepared=1;}
        else s->error=7;
        s->gate_after=gate;
        /* Deliberately one-way for this boot. A later native setter remains
         * effective; no temporary restore window or continuously forced gate. */
    }
    int empty_pair=!pair.object && !pair.control;
    if(shq_release(image,&pair))s->released=1;
    else s->error=8;
    /* Only untouched transient readiness/lease cases retry. Wrong live types,
     * profile/custom modes and failed writes remain explicit refusals. */
    if(s->released && (s->error==6 || (s->error==4 && empty_pair)))s->attempted=0;
    return s->prepared && s->released && !s->error;
}
