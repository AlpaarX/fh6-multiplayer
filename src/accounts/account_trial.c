/* Bounded account-only diagnostic: authenticated UDP and pause presentation.
 * No gameplay hooks, save provider, vehicle spawning or game inputs. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/account_wire.h"
#include "accounts/account_host.h"
static volatile LONG stop_requested;
static struct {
    SOCKET socket;BOOL authenticated,auth_required,auth_expired;
    AuthSession auth;AuthRenewal renewal;unsigned peer;
    uint64_t server_epoch;unsigned char room[16];ULONGLONG server_seen,auth_started;
} net={.socket=INVALID_SOCKET,.auth_required=TRUE};
static AccountView view;
static uintptr_t target_base;
static void sp_poll_launcher_stop(void) {}
static void trial_account_begin(const unsigned char id[16],const unsigned char key[32],const unsigned char room[16])
{
    unsigned char capability[32],player[32];char account[65]={0};const char *hex="0123456789abcdef";
    account_credentials(id,key,room,capability,player);
    for(unsigned i=0;i<32;i++) { account[2*i]=hex[player[i]>>4];account[2*i+1]=hex[player[i]&15]; }
    account_view_begin(&view,net.auth.session,room,account);auth_erase(capability,sizeof(capability));auth_erase(player,sizeof(player));
}
#define NET_AUTH_ACCOUNT_READY(id,key,room) trial_account_begin(id,key,room)
#include "session/auth_transport.h"
static DWORD target(void)
{
    DWORD pid=0;HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W p={.dwSize=sizeof(p)};
    if(Process32FirstW(snap,&p))do { if(!lstrcmpiW(p.szExeFile,L"forzahorizon6.exe")) { if(pid) { pid=0;break; }pid=p.th32ProcessID; } }while(Process32NextW(snap,&p));
    CloseHandle(snap);if(!pid)return 0;
    snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snap==INVALID_HANDLE_VALUE)return 0;
    MODULEENTRY32W module={.dwSize=sizeof(module)};BOOL valid=FALSE;BYTE digest[32];
    if(Module32FirstW(snap,&module))do {
        if(!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) {
            target_base=(uintptr_t)module.modBaseAddr;
            valid=hash_file(module.szExePath,digest) && !memcmp(digest,expected_digest,32);break;
        }
    }while(Module32NextW(snap,&module));
    CloseHandle(snap);return valid ? pid:0;
}
void entry(void)
{
    DWORD pid=target();if(!pid) { puts("ACCOUNT_TRIAL=unsupported-or-missing-game");ExitProcess(2); }
    HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!game)ExitProcess(2);
    char inspect[4]={0};
    if(GetEnvironmentVariableA("FH6MP_ACCOUNT_INSPECT",inspect,sizeof(inspect))==1 && inspect[0]=='1') {
        HANDLE process=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);if(!process)ExitProcess(2);
        const uintptr_t rows[3][6]={{0xA9B8560,0x39A3EB0,0x39B0200,0x6518720,0xA9B8EF0,0},
            {0xA9B84E0,0x39A4BC0,0x39B0D30,0x6CFA1F8,0xA9B8EF0,0},
            {0xAA851D0,0x4306830,0x4314520,0x6E551B8,0xAA89DB0,0}};
        for(unsigned i=0;i<3;i++) {
            MEMORY_BASIC_INFORMATION info={0};uintptr_t fields[10]={0};
            BOOL queried=VirtualQueryEx(process,(void *)(target_base+rows[i][0]),&info,sizeof(info))==sizeof(info);
            const unsigned offsets[5]={0,4,5,7,9};BOOL match=TRUE;
            for(unsigned j=0;j<5;j++) {
                unsigned at=offsets[j];uintptr_t expected=target_base+(j ? rows[i][j]:0x63F8CF8);
                if(!read_exact(process,target_base+rows[i][0]+at*8,&fields[at],8) || fields[at]!=expected)match=FALSE;
            }
            printf("ACCOUNT_GUARD_DESCRIPTOR index=%u queried=%d state=%lx protect=%lx matching=%d\n",i,queried,info.State,info.Protect,match);
        }
        IMAGE_DOS_HEADER dos;IMAGE_NT_HEADERS64 nt;
        if(read_exact(process,target_base,&dos,sizeof(dos)) && read_exact(process,target_base+dos.e_lfanew,&nt,sizeof(nt)))
            printf("ACCOUNT_GUARD_IMAGE size=%lx expected=b3c0000\n",nt.OptionalHeader.SizeOfImage);
        CloseHandle(process);ExitProcess(0);
    }
    WSADATA wsa;if(WSAStartup(MAKEWORD(2,2),&wsa))ExitProcess(2);
    char port[16]={0};if(!GetEnvironmentVariableA("FH6MP_RELAY_PORT",port,sizeof(port)))ExitProcess(2);
    char *end;unsigned long number=strtoul(port,&end,10);if(*end || !number || number>65535)ExitProcess(2);
    net.socket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);u_long nonblocking=1;
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons((u_short)number),.sin_addr={.s_addr=htonl(INADDR_LOOPBACK)}};
    if(net.socket==INVALID_SOCKET || connect(net.socket,(struct sockaddr *)&address,sizeof(address)) || ioctlsocket(net.socket,FIONBIO,&nonblocking) || !net_authenticate())ExitProcess(3);
    unsigned char nonce[16]={7},request[ACCOUNT_REQUEST_BYTES],raw[AUTH_MAX_PACKET],decoded[AUTH_MAX_PAYLOAD];
    account_wire_request(request,nonce);ULONGLONG start=GetTickCount64(),sent=0,reported=0;
    uint64_t first_credits=0,first_names=0,final_credits=0,final_names=0;BOOL have_baseline=FALSE;
    unsigned offered=0,last_status=0;BOOL failed=FALSE,game_exited=FALSE;
    while(GetTickCount64()-start<30000 && net_server_live()) {
        ULONGLONG now=GetTickCount64();
        DWORD exit_code=STILL_ACTIVE;
        if(!GetExitCodeProcess(game,&exit_code) || exit_code!=STILL_ACTIVE) {
            printf("ACCOUNT_TRIAL game_exited=yes windows_exit_code=0x%08lx\n",exit_code);fflush(NULL);
            game_exited=failed=TRUE;break;
        }
        if(!sent || now-sent>=500) { net_send(request,sizeof(request));sent=now; }
        for(unsigned i=0;i<16;i++) {
            int got=recv(net.socket,(char *)raw,sizeof(raw),0);if(got==SOCKET_ERROR)break;
            unsigned bytes=auth_unwrap(&net.auth,raw,(unsigned)got,decoded);if(!bytes)continue;net.server_seen=now;
            AccountSnapshot snapshot;
            if(account_wire_read(&snapshot,decoded,bytes,net.auth.session,nonce) && account_view_offer(&view,view.generation,net.auth.session,&snapshot,now))++offered;
        }
        if(offered)account_host_publish(pid,&view);
        if(account_host.view && WaitForSingleObject(account_host.mutex,0)==WAIT_OBJECT_0) {
            unsigned status=account_host.view->status,error=account_host.view->error;
            final_credits=account_host.view->credits_reads;final_names=account_host.view->name_reads;
            if(status==2 && !have_baseline) { first_credits=final_credits;first_names=final_names;have_baseline=TRUE; }
            if(status!=last_status || error || now-reported>=5000) {
                printf("ACCOUNT_TRIAL status=%u error=%u snapshots=%u applies=%llu credits_reads=%llu name_reads=%llu\n",status,error,offered,
                    account_host.view->applies,account_host.view->credits_reads,account_host.view->name_reads);
                fflush(NULL);last_status=status;reported=now;
            }
            ReleaseMutex(account_host.mutex);if(error) { failed=TRUE;break; }
        }
        Sleep(10);
    }
    /* Keep the mapping open until UI cleanup and getter-slot restoration run. */
    account_view_leave(&view);account_host_publish(pid,&view);
    if(account_host.view && WaitForSingleObject(account_host.mutex,1000)==WAIT_OBJECT_0) {
        account_host.view->heartbeat=0;ReleaseMutex(account_host.mutex);
    }
    if(!game_exited)Sleep(500);account_host_close();net_send("FH6BYE02",8);closesocket(net.socket);WSACleanup();CloseHandle(game);
    BOOL exercised=have_baseline && final_credits>first_credits && final_names>first_names;
    printf("ACCOUNT_TRIAL complete=yes snapshots=%u native_status=%u header_exercised=%s\n",offered,last_status,exercised ? "yes":"no");fflush(NULL);
    ExitProcess(failed || !offered || last_status!=2 || !exercised ? 4:0);
}
