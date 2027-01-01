/* Actual host retirement/close APIs, using unnamed Windows kernel objects.
 * No game discovery, DLL loading, UI actions or process-memory access. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "accounts/account_host.h"
#include "accounts/garage_host.h"

#define check(condition) do { if(!(condition)) { \
    printf("presentation retirement fixture failed at line %u\n",(unsigned)__LINE__); \
    fflush(NULL);ExitProcess(2); } } while(0)

typedef struct {
    HANDLE account_mapping,account_mutex,garage_mapping,garage_mutex,owner;
    AccountShared *account;GarageFilterShared *garage;
} Consumer;
typedef struct { HANDLE mapping,mutex,owner;void *view; } HostHandles;
static Consumer consumer;
static HANDLE locks_ready,release_locks;
static DWORD release_delay;
static volatile LONG cleanup_acknowledged;

static HANDLE duplicate(HANDLE original)
{
    HANDLE copy=NULL;
    check(DuplicateHandle(GetCurrentProcess(),original,GetCurrentProcess(),&copy,0,FALSE,DUPLICATE_SAME_ACCESS));
    return copy;
}
static DWORD WINAPI owner_probe(void *argument)
{
    DWORD result=WaitForSingleObject(*(HANDLE *)argument,0);
    if(result==WAIT_OBJECT_0 || result==WAIT_ABANDONED)check(ReleaseMutex(*(HANDLE *)argument));
    return result;
}
static void check_owner(DWORD expected)
{
    HANDLE thread=CreateThread(NULL,0,owner_probe,&consumer.owner,0,NULL);check(thread!=NULL);
    check(WaitForSingleObject(thread,3000)==WAIT_OBJECT_0);
    DWORD result=0;check(GetExitCodeThread(thread,&result) && result==expected);CloseHandle(thread);
}
static void fixture_open(void)
{
    check(!account_host.view && !garage_host.shared);
    account_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(AccountShared),NULL);
    account_host.mutex=CreateMutexW(NULL,FALSE,NULL);
    check(account_host.mapping && account_host.mutex);
    account_host.view=MapViewOfFile(account_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(AccountShared));
    check(account_host.view!=NULL);
    memset(account_host.view,0,sizeof(*account_host.view));
    account_host.view->magic=ACCOUNT_SHARED_MAGIC;account_host.view->bytes=sizeof(AccountShared);
    account_host.view->heartbeat=123456;account_host.view->view.active=1;
    account_host.view->view.ready=1;account_host.view->view.updated=123456;
    account_host.attempted=TRUE;
    garage_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GarageFilterShared),NULL);
    garage_host.mutex=CreateMutexW(NULL,FALSE,NULL);garage_host.owner=CreateMutexW(NULL,TRUE,NULL);
    check(garage_host.mapping && garage_host.mutex && garage_host.owner);
    garage_host.shared=MapViewOfFile(garage_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(GarageFilterShared));
    check(garage_host.shared!=NULL);
    memset(garage_host.shared,0,sizeof(*garage_host.shared));
    garage_host.shared->magic=GARAGE_FILTER_MAGIC;garage_host.shared->bytes=sizeof(GarageFilterShared);
    garage_host.shared->heartbeat=123456;garage_host.shared->enabled=1;
    garage_host.shared->status=GARAGE_FILTER_APPLIED;garage_host.attempted=TRUE;
    consumer=(Consumer){.account_mapping=duplicate(account_host.mapping),.account_mutex=duplicate(account_host.mutex),
        .garage_mapping=duplicate(garage_host.mapping),.garage_mutex=duplicate(garage_host.mutex),.owner=duplicate(garage_host.owner)};
    consumer.account=MapViewOfFile(consumer.account_mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(AccountShared));
    consumer.garage=MapViewOfFile(consumer.garage_mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(GarageFilterShared));
    check(consumer.account && consumer.garage);check_owner(WAIT_TIMEOUT);
}
static void check_retained(HostHandles account,HostHandles garage)
{
    check(account_host.mapping==account.mapping && account_host.mutex==account.mutex && account_host.view==account.view);
    check(garage_host.mapping==garage.mapping && garage_host.mutex==garage.mutex &&
        garage_host.owner==garage.owner && garage_host.shared==garage.view);
    check(consumer.account->magic==ACCOUNT_SHARED_MAGIC && consumer.garage->magic==GARAGE_FILTER_MAGIC);
    check_owner(WAIT_TIMEOUT);
}
static void consumer_close(void)
{
    check(!account_host.view && !account_host.mapping && !account_host.mutex);
    check(!garage_host.shared && !garage_host.mapping && !garage_host.mutex && !garage_host.owner);
    /* DLL/consumer references outlive producer-side handle closure. */
    check(consumer.account->magic==ACCOUNT_SHARED_MAGIC && !consumer.account->view.active && !consumer.account->heartbeat);
    check(consumer.garage->magic==GARAGE_FILTER_MAGIC && !consumer.garage->enabled && !consumer.garage->heartbeat);
    check_owner(WAIT_OBJECT_0);
    UnmapViewOfFile(consumer.account);UnmapViewOfFile(consumer.garage);
    CloseHandle(consumer.account_mapping);CloseHandle(consumer.account_mutex);
    CloseHandle(consumer.garage_mapping);CloseHandle(consumer.garage_mutex);CloseHandle(consumer.owner);
    memset(&consumer,0,sizeof(consumer));
}
static DWORD WINAPI hold_data_mutexes(void *unused)
{
    (void)unused;
    check(WaitForSingleObject(consumer.account_mutex,1000)==WAIT_OBJECT_0);
    check(WaitForSingleObject(consumer.garage_mutex,1000)==WAIT_OBJECT_0);
    check(SetEvent(locks_ready));check(WaitForSingleObject(release_locks,10000)==WAIT_OBJECT_0);
    if(release_delay)Sleep(release_delay);
    check(ReleaseMutex(consumer.garage_mutex));check(ReleaseMutex(consumer.account_mutex));return 0;
}
static HANDLE hold_locks(DWORD delay)
{
    release_delay=delay;locks_ready=CreateEventW(NULL,TRUE,FALSE,NULL);release_locks=CreateEventW(NULL,TRUE,FALSE,NULL);
    check(locks_ready && release_locks);
    HANDLE thread=CreateThread(NULL,0,hold_data_mutexes,NULL,0,NULL);check(thread!=NULL);
    check(WaitForSingleObject(locks_ready,3000)==WAIT_OBJECT_0);return thread;
}
static void join_locks(HANDLE thread)
{
    check(WaitForSingleObject(thread,3000)==WAIT_OBJECT_0);DWORD result=1;
    check(GetExitCodeThread(thread,&result) && !result);
    CloseHandle(thread);CloseHandle(locks_ready);CloseHandle(release_locks);locks_ready=release_locks=NULL;
}
static DWORD WINAPI acknowledge_garage_cleanup(void *unused)
{
    (void)unused;ULONGLONG started=GetTickCount64();
    for(;;) {
        check(GetTickCount64()-started<3000);
        check(WaitForSingleObject(consumer.garage_mutex,1000)==WAIT_OBJECT_0);
        BOOL retired=!consumer.garage->enabled && !consumer.garage->heartbeat;
        check(ReleaseMutex(consumer.garage_mutex));
        if(retired)break;
        Sleep(1);
    }
    /* The actual close must keep producer ownership until the consumer ACK. */
    check(WaitForSingleObject(consumer.owner,0)==WAIT_TIMEOUT);
    Sleep(30);
    check(WaitForSingleObject(consumer.garage_mutex,1000)==WAIT_OBJECT_0);
    consumer.garage->status=GARAGE_FILTER_STOPPED;consumer.garage->error=0;
    InterlockedExchange(&cleanup_acknowledged,1);
    check(ReleaseMutex(consumer.garage_mutex));return 0;
}
void entry(void)
{
    fixture_open();
    HostHandles account={account_host.mapping,account_host.mutex,NULL,account_host.view};
    HostHandles garage={garage_host.mapping,garage_host.mutex,garage_host.owner,garage_host.shared};
    HANDLE blocked=hold_locks(0);ULONGLONG started=GetTickCount64();
    check(!account_host_retire() && !garage_host_retire());
    check(!account_host_retire() && !garage_host_retire());
    /* A one-second mutex wait accidentally introduced into either API fails. */
    check(GetTickCount64()-started<500);
    check(consumer.account->heartbeat==123456 && consumer.account->view.active && consumer.account->view.ready);
    check(consumer.garage->heartbeat==123456 && consumer.garage->enabled);
    check_retained(account,garage);check(SetEvent(release_locks));join_locks(blocked);
    check(account_host_retire() && garage_host_retire());
    check(!consumer.account->heartbeat && !consumer.account->view.active && !consumer.account->view.ready && !consumer.account->view.updated);
    check(!consumer.garage->heartbeat && !consumer.garage->enabled && consumer.garage->status==GARAGE_FILTER_APPLIED);
    check_retained(account,garage);
    check(account_host_retire() && garage_host_retire());check_retained(account,garage);
    account_host_close();garage_host_close();consumer_close();
    check(account_host_retire() && garage_host_retire());account_host_close();garage_host_close();

    /* Busy early retirement is retried by the real bounded close path. */
    fixture_open();blocked=hold_locks(200);
    check(!account_host_retire() && !garage_host_retire());
    check(SetEvent(release_locks));account_host_close();join_locks(blocked);
    check(!consumer.account->view.active && !consumer.account->heartbeat);
    garage_host.loaded=TRUE;cleanup_acknowledged=0;
    HANDLE cleanup=CreateThread(NULL,0,acknowledge_garage_cleanup,NULL,0,NULL);check(cleanup!=NULL);
    garage_host_close();check(cleanup_acknowledged==1);
    check(WaitForSingleObject(cleanup,3000)==WAIT_OBJECT_0);DWORD result=1;
    check(GetExitCodeThread(cleanup,&result) && !result);CloseHandle(cleanup);
    check(consumer.garage->status==GARAGE_FILTER_STOPPED);consumer_close();
    puts("presentation retirement: actual host APIs, immediate revocation, nonblocking retry, retained mappings/producer ownership and cooperative close PASS");
    fflush(NULL);ExitProcess(0);
}
