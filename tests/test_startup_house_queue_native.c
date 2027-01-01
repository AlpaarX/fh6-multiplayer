/* Post-proof actual-header fixture. All addresses belong to this process.
 * Native-call substitution cannot bypass any production read/type guard. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uintptr_t fixture_native(uintptr_t image,uintptr_t rva);
#define SHQ_NATIVE_ADDRESS(image,rva) fixture_native((image),(rva))
#include "startup/startup_house_queue_native.h"
static unsigned checks,getters,setters,disposes,destroys,fresh_calls;
static int fresh_stop,empty_getter,null_object,break_service,ignore_setter,foreign_control;
static uintptr_t image;
static unsigned char *page,*owner_control,*root,*service_control,*module,*control,*online,*selector,*selector_control;
static StartupHouseQueueState state;
static void check_at(int yes,unsigned line)
{
    ++checks;
    if(!yes){printf("house queue FAILED line %u\n",line);fflush(NULL);ExitProcess(2);}
}
#define check(x) check_at(!!(x),__LINE__)
static void put(uintptr_t p,uintptr_t x){memcpy((void *)p,&x,8);}
static void put32(uintptr_t p,uint32_t x){memcpy((void *)p,&x,4);}
static void type(unsigned char *p,uintptr_t rva){put((uintptr_t)p,image+rva);}
static void refs(unsigned char *p,uintptr_t rva,unsigned n)
{type(p,rva);put32((uintptr_t)p+8,n);put32((uintptr_t)p+12,1);}
static int fresh(void){++fresh_calls;return !fresh_stop || fresh_calls<(unsigned)fresh_stop;}
static void *owned_getter(void *service,StartupHouseQueuePair *out)
{
    ++getters;check(service==service_control+16);
    if(empty_getter)return out;
    InterlockedIncrement((volatile LONG *)(control+8));
    out->object=null_object?0:(uintptr_t)module;out->control=(uintptr_t)control;
    if(foreign_control)put((uintptr_t)control,image+0x1234);
    if(break_service)put((uintptr_t)root+8,0);
    return out;
}
static void native_setter(void *m,unsigned char gate)
{++setters;check(m==module && gate==0);if(!ignore_setter)module[0xC0]=gate;}
static void dispose(void *p)
{++disposes;check(p==control && *(LONG *)(control+8)==0 && *(LONG *)(control+12)==1 && !destroys);}
static void destroy(void *p)
{++destroys;check(p==control && disposes==1 && *(LONG *)(control+12)==0);}
static uintptr_t fixture_native(uintptr_t base,uintptr_t rva)
{
    check(base==image);
    switch(rva){case 0x48319D0:return (uintptr_t)owned_getter;
    case 0x1C5C1F0:return (uintptr_t)native_setter;
    case 0x6DDEC0:return (uintptr_t)dispose;case 0x41AE50:return (uintptr_t)destroy;}
    check(0);return 0;
}
static unsigned char *alloc(void)
{unsigned char *p=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);check(p);return p;}
static void reset(void)
{
    unsigned char *all[]={page,owner_control,root,service_control,module,control,online,selector,selector_control};
    for(unsigned i=0;i<sizeof(all)/sizeof(all[0]);i++)memset(all[i],0,4096);
    memset(&state,0,sizeof(state));getters=setters=disposes=destroys=fresh_calls=0;
    fresh_stop=empty_getter=null_object=break_service=ignore_setter=foreign_control=0;
    static const unsigned char getter[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xda,0x48,0x8b,
        0xf9,0x44,0x8b,0x05,0x59,0x44,0x3a,0x06,0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0};
    static const unsigned char setter[]={0x88,0x91,0xc0,0,0,0,0xc3};
    memcpy((void *)(image+0x48319D0),getter,sizeof(getter));memcpy((void *)(image+0x1C5C1F0),setter,sizeof(setter));
    put(image+0x6A5A6B0,image+0x6DDEC0);put(image+0x6A5A6B8,image+0x41AE50);
    put32(image+0xA96EEAC,GetCurrentThreadId());put(image+0xA882A18,(uintptr_t)root);
    put(image+0xA7CCE40,(uintptr_t)online);
    type(page,0x713E160);page[0x3E1]=page[0x514]=1;put32((uintptr_t)page+0x4F8,5);
    put((uintptr_t)page+0x470,(uintptr_t)owner_control+16);put((uintptr_t)page+0x478,(uintptr_t)owner_control);
    refs(owner_control,0x6C174B0,2);type(owner_control+16,0x6C16B58);
    put((uintptr_t)owner_control+24,(uintptr_t)service_control+16);
    type(root,0x6A59958);put((uintptr_t)root+8,(uintptr_t)service_control+16);
    put((uintptr_t)root+16,(uintptr_t)service_control);
    refs(service_control,0x6A5A5A8,2);type(service_control+16,0x6E100A0);
    refs(control,0x6A5A6B0,1);type(module,0x69AA988);module[0xC0]=1;
    put((uintptr_t)module+0xE0,15);put32((uintptr_t)module+0x164,UINT32_MAX);
    put((uintptr_t)module+0x188,(uintptr_t)selector);put((uintptr_t)module+0x190,(uintptr_t)selector_control);
    type(selector,0x6A0E460);put32((uintptr_t)selector_control+8,1);
}
static int apply(void){return startup_house_queue_apply(image,page,fresh,&state);}
static void balanced(void)
{check(*(LONG *)(control+8)==1 && *(LONG *)(control+12)==1);check(!disposes && !destroys);}
static void rejected(unsigned error)
{
    unsigned char before[4096];memcpy(before,module,sizeof(before));
    check(!apply());check(state.error==error);check(!setters);
    check(!memcmp(before,module,sizeof(before)));balanced();
}
static void contracts(void)
{
    reset();unsigned char before[4096];memcpy(before,module,sizeof(before));
    check(apply());before[0xC0]=0;check(!memcmp(before,module,sizeof(before)));
    check(state.applied && state.prepared && state.released && state.selector_ready && !state.error);
    check(state.gate_before==1 && state.gate_after==0 && getters==1 && setters==1);balanced();
    check(apply() && getters==1 && setters==1);
    /* Native preference remains one-shot even if another native path changes it. */
    module[0xC0]=1;check(apply() && module[0xC0]==1 && setters==1);
    reset();module[0xC0]=0;check(apply());check(state.already_false && !state.applied && !setters);balanced();
    check(apply() && getters==1 && !setters);
    reset();put((uintptr_t)module+0x188,0);put((uintptr_t)module+0x190,0);
    check(apply() && !state.selector_ready);balanced();
    reset();put32((uintptr_t)selector_control+8,0);check(apply() && !state.selector_ready);balanced();
    reset();type(selector,0x1234);rejected(5);check(state.attempted && state.released);
    check(!apply() && getters==1);
    reset();type(module,0x1234);rejected(5);
    reset();module[0xC8]='X';rejected(5);
    reset();put((uintptr_t)module+0xD8,1);rejected(5);
    reset();put32((uintptr_t)module+0x164,0);rejected(5);
    reset();online[8]=1;rejected(5);
    reset();module[0xC0]=2;rejected(5);
    reset();put((uintptr_t)module+0xE0,1048577);rejected(5);
    reset();put32((uintptr_t)selector_control+8,INT32_MAX);rejected(5);
    /* Empty heap-backed boot strings are supported, with the same guard. */
    reset();put((uintptr_t)module+0xC8,(uintptr_t)selector+16);put((uintptr_t)module+0xE0,31);
    check(apply());balanced();
    reset();page[0x514]=0;rejected(1);check(!getters && !state.attempted);
    page[0x514]=1;check(apply());
    reset();put32(image+0xA96EEAC,GetCurrentThreadId()+1);rejected(1);check(!getters);
    reset();put((uintptr_t)root+8,0);rejected(1);check(!getters);
    reset();*(unsigned char *)(image+0x48319D0)=0;rejected(3);check(!getters && !state.attempted);
    reset();put32((uintptr_t)owner_control+8,0);rejected(1);check(!getters);
    reset();fresh_stop=1;check(!apply() && !state.attempted && !getters && !setters);balanced();
    reset();fresh_stop=2;rejected(6);check(state.released && !state.attempted && getters==1);
    fresh_stop=0;check(apply() && getters==2 && setters==1);balanced();
    reset();break_service=1;rejected(6);check(state.released && !state.attempted);
    reset();empty_getter=1;rejected(4);check(state.released && !state.attempted);
    empty_getter=0;check(apply() && getters==2);
    reset();null_object=1;rejected(4);check(state.released && state.attempted);
    /* Unknown returned ownership never triggers guessed release or setter.
     * Getter's own +1 is left intact for diagnosis; no foreign VT is called. */
    reset();foreign_control=1;check(!apply() && state.error==8 && !state.released);
    check(!setters && !disposes && !destroys && module[0xC0]==1 && *(LONG *)(control+8)==2);
    check(!apply() && getters==1 && *(LONG *)(control+8)==2);
    reset();ignore_setter=1;check(!apply() && state.error==7 && state.released && setters==1);balanced();
    check(!apply() && setters==1 && getters==1);
    reset();DWORD old=0;check(VirtualProtect(module,4096,PAGE_READONLY,&old));rejected(5);
    check(VirtualProtect(module,4096,PAGE_READWRITE,&old));
    /* Last owned reference disposes before destroying its native control. */
    reset();put32((uintptr_t)control+8,0);check(apply());
    check(disposes==1 && destroys==1 && *(LONG *)(control+8)==0 && *(LONG *)(control+12)==0);
    check(state.released && state.prepared);
    reset();check(!startup_house_queue_apply(image,page,NULL,&state));check(!getters && !setters);
    check(!startup_house_queue_apply(image,NULL,fresh,&state));check(!state.attempted);
}
void entry(void)
{
    image=(uintptr_t)VirtualAlloc(NULL,0xAB00000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);check(image);
    page=alloc();owner_control=alloc();root=alloc();service_control=alloc();module=alloc();control=alloc();
    online=alloc();selector=alloc();selector_control=alloc();contracts();
    printf("startup house queue actual-header contract PASS (%u checks); no game access\n",checks);
    fflush(NULL);ExitProcess(0);
}
