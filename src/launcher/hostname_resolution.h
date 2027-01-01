#pragma once
/* One static, process-lifetime context is retained until the resolver returns.
 * Logical cancellation never frees worker data or starts a second worker. */
static BOOL create_client(BOOL host,BOOL check);
static void public_status_start(void);
static void public_probe_close(void);
static int endpoint_current(LauncherEndpoint *endpoint);
static struct {
    LauncherEndpoint selected;
    char name[64],address[64];
    int result;
} hostname_work;
static struct { LauncherEndpoint selected;char address[64];BOOL valid;ULONGLONG expires; } hostname_cache;
static HANDLE hostname_thread;
static ULONGLONG hostname_deadline;
static BOOL hostname_cancelled;
static int hostname_action,hostname_mode;
enum { HOSTNAME_STATUS=1,HOSTNAME_CONNECT,HOSTNAME_HOST };
static DWORD WINAPI hostname_worker(void *unused)
{
    (void)unused;
    struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM,.ai_protocol=IPPROTO_UDP},*answers=NULL;
    hostname_work.result=getaddrinfo(hostname_work.name,NULL,&hints,&answers);
    if(!hostname_work.result) {
        hostname_work.result=WSAHOST_NOT_FOUND;
        for(struct addrinfo *answer=answers;answer;answer=answer->ai_next) {
            if(answer->ai_family!=AF_INET || answer->ai_addrlen<sizeof(struct sockaddr_in))continue;
            struct sockaddr_in *address=(struct sockaddr_in *)answer->ai_addr;
            if(address->sin_addr.s_addr==INADDR_ANY || address->sin_addr.s_addr==INADDR_NONE)continue;
            if(InetNtopA(AF_INET,&address->sin_addr,hostname_work.address,sizeof(hostname_work.address))) { hostname_work.result=0;break; }
        }
    }
    if(answers)freeaddrinfo(answers);return 0;
}
static void hostname_cancel(void)
{ hostname_cancelled=TRUE;hostname_cache.valid=FALSE; }
static BOOL hostname_transport(const LauncherEndpoint *selected,char *out,int capacity)
{
    IN_ADDR address;
    if(InetPtonW(AF_INET,selected->address,&address)==1) {
        return address.s_addr!=INADDR_ANY && address.s_addr!=INADDR_NONE &&
            InetNtopA(AF_INET,&address,out,(DWORD)capacity)!=NULL;
    }
    if(hostname_cache.valid && GetTickCount64()<hostname_cache.expires && launcher_endpoint_equal(selected,&hostname_cache.selected)) {
        if(strlen(hostname_cache.address)>=(size_t)capacity)return FALSE;
        strcpy(out,hostname_cache.address);return TRUE;
    }
    return FALSE;
}
static void hostname_dispatch(int action)
{
    if(action==HOSTNAME_STATUS)public_status_start();
    else create_client(action==HOSTNAME_HOST,FALSE);
}
static void hostname_begin(int action)
{
    LauncherEndpoint selected={0};char address[64];
    if(child)return;
    public_probe_close();
    if(!endpoint_current(&selected)) { error(L"Enter an IPv4 address or ASCII hostname of up to 63 characters and a valid port.");return; }
    if(hostname_transport(&selected,address,sizeof(address))) {
        /* A direct action cancels any previous deferred connection. */
        hostname_cancelled=TRUE;hostname_dispatch(action);return;
    }
    if(hostname_thread) {
        hostname_cancelled=TRUE;
        status(L"Previous address lookup is finishing",L"Only one DNS lookup runs at a time. Wait for it to finish, then try again.");return;
    }
    hostname_cache.valid=FALSE;hostname_cancelled=FALSE;hostname_action=action;
    hostname_mode=(int)SendMessageW(slot_choice,CB_GETCURSEL,0,0);
    memset(&hostname_work,0,sizeof(hostname_work));hostname_work.selected=selected;
    if(!WideCharToMultiByte(CP_UTF8,0,selected.address,-1,hostname_work.name,sizeof(hostname_work.name),NULL,NULL))return;
    hostname_deadline=GetTickCount64()+3000;
    hostname_thread=CreateThread(NULL,0,hostname_worker,NULL,0,NULL);
    if(!hostname_thread) { hostname_cancelled=TRUE;status(L"Address lookup unavailable",L"Could not start address lookup. Try an IPv4 address instead.");return; }
    status(L"Looking up server address",L"Waiting up to 3 seconds for an IPv4 address. Editing the endpoint or connection mode cancels this request.");
}
static void hostname_tick(void)
{
    if(!hostname_thread)return;
    LauncherEndpoint selected={0};
    if(child || closing || !endpoint_current(&selected) || !launcher_endpoint_equal(&selected,&hostname_work.selected) ||
       hostname_mode!=(int)SendMessageW(slot_choice,CB_GETCURSEL,0,0))hostname_cancelled=TRUE;
    if(!hostname_cancelled && GetTickCount64()>=hostname_deadline) {
        hostname_cancelled=TRUE;
        status(L"Address lookup timed out",L"No connection was started. Try the server's IPv4 address, or retry after the system lookup finishes.");
    }
    if(WaitForSingleObject(hostname_thread,0)!=WAIT_OBJECT_0)return;
    CloseHandle(hostname_thread);hostname_thread=NULL;
    if(hostname_cancelled)return;
    if(hostname_work.result) { status(L"Server hostname not found",L"Check the hostname and DNS connection, or enter the server's IPv4 address.");return; }
    hostname_cache.selected=hostname_work.selected;strcpy(hostname_cache.address,hostname_work.address);hostname_cache.valid=TRUE;hostname_cache.expires=GetTickCount64()+60000;
    hostname_dispatch(hostname_action);
}
static void hostname_detach(void)
{
    hostname_cancel();
    if(hostname_thread)CloseHandle(hostname_thread);hostname_thread=NULL;
    /* Worker touches only static memory until ExitProcess; no freed context. */
}
