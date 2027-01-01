/* Host-side fallback admission only. Uses a private unnamed mutex/MMF image;
 * no game discovery, DLL loading, native calls, input or process writes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "native/process_support.h"
#include "accounts/garage_host.h"
#define check(x) do { if(!(x)) { printf("delivery host fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2); } } while(0)
static GarageFilterShared storage;
static HANDLE locked,unlock;
static DWORD WINAPI hold_mutex(void *unused)
{
    (void)unused;check(WaitForSingleObject(garage_host.mutex,1000)==WAIT_OBJECT_0);
    SetEvent(locked);check(WaitForSingleObject(unlock,3000)==WAIT_OBJECT_0);
    check(ReleaseMutex(garage_host.mutex));return 0;
}
static HANDLE begin_busy(void)
{
    ResetEvent(locked);ResetEvent(unlock);HANDLE thread=CreateThread(NULL,0,hold_mutex,NULL,0,NULL);check(thread!=NULL);
    check(WaitForSingleObject(locked,1000)==WAIT_OBJECT_0);return thread;
}
static void end_busy(HANDLE thread)
{ SetEvent(unlock);check(WaitForSingleObject(thread,1000)==WAIT_OBJECT_0);CloseHandle(thread); }
void entry(void)
{
    AccountView account={.active=1,.generation=1};account.session[0]=1;
    uint64_t now=GetTickCount64();storage.magic=GARAGE_FILTER_MAGIC;storage.bytes=sizeof(storage);storage.enabled=1;storage.heartbeat=now;
    garage_host.shared=&storage;garage_host.loaded=1;garage_host.mutex=CreateMutexW(NULL,FALSE,NULL);
    locked=CreateEventW(NULL,TRUE,FALSE,NULL);unlock=CreateEventW(NULL,TRUE,FALSE,NULL);
    check(garage_host.mutex && locked && unlock);
    HANDLE thread=begin_busy();check(garage_host_delivery_blocked(&account,now,4147));end_busy(thread);
    /* Ordinary native cars have no catalogue intent and retain their path. */
    check(!garage_host_delivery_blocked(&account,now,4147));
    thread=begin_busy();check(!garage_host_delivery_blocked(&account,now,4147));
    /* A newly published intent fences an earlier inactive cache before native
     * donor loading can start, even while its publisher still holds the lock. */
    storage.delivery_serial=10;check(garage_host_delivery_blocked(&account,now,4147));end_busy(thread);
    storage.committed=(GarageSelectionCommit){.serial=10,.generation=1,.model=342};storage.committed.session[0]=1;
    storage.delivery_serial=10;storage.delivery_target=342;storage.delivery_status=1;
    check(garage_host_delivery_blocked(&account,now,4147));check(garage_host_delivery_blocked(&account,now,342));
    thread=begin_busy();check(garage_host_delivery_blocked(&account,now,4147));end_busy(thread);
    /* Descriptor transfer alone cannot authorize an unchanged native donor. */
    storage.delivery_status=3;
    check(garage_host_delivery_blocked(&account,now,4147));check(!garage_host_delivery_blocked(&account,now,342));
    thread=begin_busy();check(garage_host_delivery_blocked(&account,now,4147));check(!garage_host_delivery_blocked(&account,now,342));end_busy(thread);
    thread=begin_busy();account.generation++;check(garage_host_delivery_blocked(&account,now,342));account.generation--;
    account.session[0]=2;check(garage_host_delivery_blocked(&account,now,342));account.session[0]=1;
    storage.delivery_serial++;check(garage_host_delivery_blocked(&account,now,342));storage.delivery_serial--;end_busy(thread);
    /* A stale producer cannot revoke the cached target constraint. */
    check(garage_host_delivery_blocked(&account,now+GARAGE_FILTER_TTL+1,4147));
    check(!garage_host.delivery_known && garage_host.delivery_active);
    thread=begin_busy();check(garage_host_delivery_blocked(&account,now,342));end_busy(thread);
    storage.committed.session[0]=2;check(garage_host_delivery_blocked(&account,now,4147));storage.committed.session[0]=1;
    storage.bytes--;check(garage_host_delivery_blocked(&account,now,4147));storage.bytes++;
    storage.heartbeat=now;storage.delivery_status=4;
    check(garage_host_delivery_blocked(&account,now,4147));check(garage_host_delivery_blocked(&account,now,342));
    storage.delivery_status=5;check(garage_host_delivery_blocked(&account,now,4147));
    /* A newer explicit stock selection clears only its previous intent. */
    storage.committed.serial=11;storage.committed.model=4147;
    check(!garage_host_delivery_blocked(&account,now,4147));
    thread=begin_busy();check(!garage_host_delivery_blocked(&account,now,4147));end_busy(thread);
    storage.committed.serial=12;storage.committed.model=342;storage.delivery_serial=12;storage.delivery_status=1;
    check(garage_host_delivery_blocked(&account,now,4147));
    storage.enabled=0;check(!garage_host_delivery_blocked(&account,now,4147));
    check(!garage_host.delivery_known);
    storage.enabled=1;check(garage_host_delivery_blocked(&account,now,4147));
    account.active=0;check(!garage_host_delivery_blocked(&account,now,4147));check(!garage_host.delivery_known);
    CloseHandle(garage_host.mutex);CloseHandle(locked);CloseHandle(unlock);
    puts("garage delivery host: coherent cached fence during contention, new-intent refusal, target sample gating, stale invalidation and leave PASS");fflush(NULL);ExitProcess(0);
}
