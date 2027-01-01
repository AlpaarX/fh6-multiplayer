#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "build/money_hook.h"
extern unsigned money_fixture_call(void *,void *,void *);
extern void money_fixture_resume(void);
#define PUT(off,type,val) (*(type *)(blob+(off))=(val))
void entry(void)
{
    unsigned char *blob=VirtualAlloc(NULL,sizeof(money_hook_bytes),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!blob)ExitProcess(1);memcpy(blob,money_hook_bytes,sizeof(money_hook_bytes));
    PUT(MONEY_RESUME,uintptr_t,(uintptr_t)money_fixture_resume);DWORD old;
    if(!VirtualProtect(blob,4096,PAGE_EXECUTE_READ,&old))ExitProcess(1);
    uint64_t cell[2]={12345,0},other[2]={555,0};unsigned char context[128]={0};void *caller=context+0x4c;
    memcpy(context,"Credits",8);
    int ok=money_fixture_call(cell,caller,blob)==12345 && *(uint64_t *)(blob+MONEY_RING+8)==(uintptr_t)cell &&
        *(uint64_t *)(blob+MONEY_RING+16)==(uintptr_t)caller;
    PUT(MONEY_VALUE,uint32_t,777777);PUT(MONEY_TARGET,uintptr_t,(uintptr_t)cell);PUT(MONEY_CONTEXT,uintptr_t,(uintptr_t)caller);
    PUT(MONEY_DEADLINE,uint64_t,UINT64_MAX);PUT(MONEY_REQUEST,uint32_t,1);
    ok=ok && money_fixture_call(other,caller,blob)==555 && *(uint32_t *)(blob+MONEY_REQUEST)==1;
    ok=ok && money_fixture_call(cell,context,blob)==12345 && *(uint32_t *)(blob+MONEY_REQUEST)==1;
    PUT(MONEY_DEADLINE,uint64_t,0);
    ok=ok && money_fixture_call(cell,caller,blob)==12345 && *(uint32_t *)(blob+MONEY_REQUEST)==3;
    PUT(MONEY_DEADLINE,uint64_t,UINT64_MAX);PUT(MONEY_REQUEST,uint32_t,1);
    ok=ok && money_fixture_call(cell,caller,blob)==777777 && *(uint32_t *)(blob+MONEY_REQUEST)==2;
    *(uint32_t *)cell=888;
    ok=ok && money_fixture_call(cell,caller,blob)==888; /* one shot, spending is never frozen */
    for(unsigned i=0;i<600;i++)ok=ok && money_fixture_call(cell,caller,blob)==888;
    ok=ok && !*(uint32_t *)(blob+MONEY_ACTIVE) && *(uint64_t *)(blob+MONEY_SEQUENCE)==606;
    VirtualFree(blob,0,MEM_RELEASE);printf("TRAINER_MONEY_NATIVE_HOOK_CONTEXT_FILTER_EXPIRED_LEASE_ONE_SHOT_AND_RING_WRAP=%s\n",ok ? "PASS":"FAIL");ExitProcess(ok ? 0:1);
}
