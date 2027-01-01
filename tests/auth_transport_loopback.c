/* Host shim runs the actual Windows transport logic against real loopback UDP.
 * No game/process APIs or native object creation exist in this executable. */
#define _POSIX_C_SOURCE 200809L
#include <sys/socket.h>
#include <sys/random.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "session/auth_wire.h"
#include "accounts/car_wire.h"
#include "motion/pose_wire.h"
typedef int BOOL;typedef unsigned long DWORD;typedef unsigned long long ULONGLONG;typedef unsigned long HCRYPTPROV;
#define TRUE 1
#define FALSE 0
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define PROV_RSA_AES 24
#define CRYPT_VERIFYCONTEXT 0
static volatile long stop_requested;
static ULONGLONG clock_offset;
static unsigned random_failures,random_calls;
static ULONGLONG GetTickCount64(void) { struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (ULONGLONG)t.tv_sec*1000+t.tv_nsec/1000000+clock_offset; }
static void Sleep(unsigned ms) { struct timespec t={ms/1000,(long)(ms%1000)*1000000};nanosleep(&t,NULL); }
static long InterlockedCompareExchange(volatile long *p,long value,long expected) { long old=*p;if(old==expected)*p=value;return old; }
static long InterlockedExchange(volatile long *p,long value) { long old=*p;*p=value;return old; }
static DWORD GetEnvironmentVariableA(const char *name,char *out,unsigned size) { const char *v=getenv(name);if(!v)return 0;size_t n=strlen(v);if(n>=size)return n+1;memcpy(out,v,n+1);return n; }
static BOOL SetEnvironmentVariableA(const char *name,const char *value) { return value ? !setenv(name,value,1):!unsetenv(name); }
static BOOL CryptAcquireContextW(HCRYPTPROV *p,const void *a,const void *b,int type,int flags) { (void)a;(void)b;(void)type;(void)flags;*p=1;return TRUE; }
static BOOL CryptGenRandom(HCRYPTPROV p,unsigned size,unsigned char *out) { (void)p;++random_calls;if(random_failures)return FALSE;return getrandom(out,size,0)==(long)size; }
static void CryptReleaseContext(HCRYPTPROV p,int flags) { (void)p;(void)flags; }
static const unsigned char expected_digest[32]={0xb8,0xc1,0x8e,0xc8,0x8a,0xb3,0x14,0x3d,0xa0,0x3c,0x3b,0xb9,0xbd,0x9d,0x07,0x61,0xf2,0x3e,0x00,0xf8,0x09,0xb1,0xbd,0x9d,0x50,0xcf,0x07,0x49,0x6e,0x5d,0x1c,0xe5};
static struct { int socket;BOOL authenticated,auth_required,auth_expired;AuthSession auth;unsigned peer;uint64_t server_epoch;unsigned char room[16];ULONGLONG server_seen,auth_started;AuthRenewal renewal; } net={.socket=INVALID_SOCKET,.auth_required=TRUE};
static BOOL cancel_during_capabilities;
static void sp_poll_launcher_stop(void) { if(cancel_during_capabilities && net.authenticated)stop_requested=1; }
#include "session/auth_transport.h"
static int car_use_loopback(void)
{
    CarUse car={.supported=1};unsigned char nonce[16],request[CAR_USE_REQUEST],raw[AUTH_MAX_PACKET],decoded[AUTH_MAX_PAYLOAD];
    NetPose pose={.magic={'F','H','6','P','O','S','E','1'},.kind=1,.peer=net.peer,.stream=17,.sequence=1,.car_id=4222,
        .position={0,100,0},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    memcpy(pose.room,net.room,16);
    /* Even a malicious early pose is rejected by the real server. */
    if(net_send(&pose,sizeof(pose))!=sizeof(pose))return 30;
    for(unsigned round=0;round<2;round++) {
        uint32_t model=round ? 99:4222;memset(nonce,round+1,sizeof(nonce));
        if(!car_use_request(&car,17,model,nonce,request) || net_send(request,sizeof(request))!=sizeof(request))return 31;
        ULONGLONG deadline=GetTickCount64()+1500;
        while(car.pending && GetTickCount64()<deadline) {
            int count=recv(net.socket,raw,sizeof(raw),0);
            if(count>0) {
                unsigned bytes=auth_unwrap(&net.auth,raw,(unsigned)count,decoded);
                if(bytes)car_use_receive(&car,net.auth.session,decoded,bytes,GetTickCount64());
            }
            Sleep(5);
        }
        if(car.pending || !car.enforced || (round ? car.status!=403 || car.allowed:car.status || !car.allowed))return 32;
        if(car_use_allowed(&car,17,model,GetTickCount64())!=(round==0))return 33;
        pose.car_id=model;pose.sequence++;
        if(net_send(&pose,sizeof(pose))!=sizeof(pose))return 34;
        Sleep(30);
    }
    net_send("FH6BYE02",8);close(net.socket);puts("CAR_NATIVE_OWNED_INSTANCE_LOOPBACK=PASS");return 0;
}
int main(int argc,char **argv)
{
    if(argc!=2 && argc!=3)return 2;net.socket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(net.socket<0)return 2;
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons((unsigned short)strtoul(argv[1],NULL,10)),.sin_addr={.s_addr=htonl(INADDR_LOOPBACK)}};
    if(connect(net.socket,(struct sockaddr *)&address,sizeof(address)) || fcntl(net.socket,F_SETFL,O_NONBLOCK))return 2;
    cancel_during_capabilities=argc==3 && !strcmp(argv[2],"cap-refuse-cancel");
    if(!net_authenticate()) {
        if(argc==3 && !strncmp(argv[2],"cap-refuse-",11)) {
            if(net.authenticated || net.peer || net.server_epoch || auth_nonzero(net.room,16) ||
               auth_nonzero((const unsigned char *)&net.auth,sizeof(net.auth)) ||
               auth_nonzero((const unsigned char *)&net.renewal,sizeof(net.renewal)) || net.server_seen || net.auth_started ||
               getenv("FH6MP_AUTH_ID") || getenv("FH6MP_AUTH_KEY"))return 20;
            close(net.socket);puts("AUTH_NATIVE_CAPABILITIES_REFUSED=PASS");return 0;
        }
        close(net.socket);return 3;
    }
    if(argc==3 && !strncmp(argv[2],"cap-refuse-",11))return 21;
    if(net.renewal.deadline!=net.auth_started+AUTH_LIFETIME_MS)return 22;
    if(!net_server_live() || getenv("FH6MP_AUTH_ID") || getenv("FH6MP_AUTH_KEY"))return 4;
    if(argc==3 && !strcmp(argv[2],"car-use"))return car_use_loopback();
    NetPose pose={.magic={'F','H','6','P','O','S','E','1'},.kind=2,.peer=net.peer,.stream=17,.sequence=1,.car_id=4222,.position={0,100,0},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    memcpy(pose.room,net.room,16);if(net_send(&pose,sizeof(pose))!=sizeof(pose))return 5;
    ULONGLONG deadline=GetTickCount64()+1500;unsigned char raw[AUTH_MAX_PACKET],decoded[AUTH_MAX_PAYLOAD];BOOL control=FALSE;
    while(GetTickCount64()<deadline && !control) {
        int n=recv(net.socket,raw,sizeof(raw),0);if(n>0) {
            unsigned size=auth_unwrap(&net.auth,raw,(unsigned)n,decoded);
            if(size==100 && !memcmp(decoded,"FH6CTL02",8) && auth_u64(decoded+8)==net.server_epoch && auth_u64(decoded+24)==17)control=TRUE;
        }
        Sleep(5);
    }
    if(!control)return 6;
    if(argc==3 && (!strcmp(argv[2],"renewal") || !strcmp(argv[2],"unsupported"))) {
        AuthSession initial=net.auth;ULONGLONG admitted=net.auth_started;uint64_t epoch=net.server_epoch;unsigned slot=net.peer;
        for(unsigned round=0;round<3;round++) {
            unsigned advance=round<2 ? 540000:130000;
            printf("AUTH_TEST_ADVANCE=%u\n",advance);fflush(NULL);
            char resume[16];if(!fgets(resume,sizeof(resume),stdin))return 10;
            clock_offset+=advance;net.server_seen+=advance;
            if(!net_server_live())return 11;
            if(round==2)break;
            if(round==0) {
                unsigned calls=random_calls;uint64_t old_deadline=net.renewal.deadline;random_failures=1;
                for(unsigned i=0;i<100;i++)net_auth_renew_tick();
                random_failures=0;
                if(random_calls!=calls+1 || net.renewal.pending || net.renewal.deadline!=old_deadline)return 16;
                Sleep(260);
            }
            deadline=GetTickCount64()+1500;uint64_t accepted_deadline=0;
            while(GetTickCount64()<deadline) {
                net_auth_renew_tick();
                int n=recv(net.socket,raw,sizeof(raw),0);
                if(n>0) {
                    unsigned size=auth_unwrap(&net.auth,raw,(unsigned)n,decoded);
                    if(size) {
                        net.server_seen=GetTickCount64();
                        if(size>=8 && !memcmp(decoded,"FH6RNO02",8)) {
                            if(auth_renewal_receive(&net.renewal,GetTickCount64(),decoded,size)) {
                                if(accepted_deadline)return 12;accepted_deadline=net.renewal.deadline;
                            } else if(accepted_deadline && net.renewal.deadline!=accepted_deadline)return 13;
                        }
                    }
                }
                if(accepted_deadline && GetTickCount64()+800>=deadline)break;
                Sleep(5);
            }
            if(!strcmp(argv[2],"unsupported")) {
                if(accepted_deadline || !net.renewal.pending || net.renewal.deadline!=admitted+AUTH_LIFETIME_MS)return 17;
                puts("AUTH_TEST_ADVANCE=60001");fflush(NULL);
                if(!fgets(resume,sizeof(resume),stdin))return 18;
                clock_offset+=60001;net.server_seen+=60001;
                if(net_server_live() || !stop_requested)return 19;
                close(net.socket);puts("AUTH_NATIVE_UNSUPPORTED_RENEWAL=PASS");return 0;
            }
            if(!accepted_deadline || net.renewal.confirmed_counter!=round+1 || net.renewal.pending)return 14;
            if(net.auth_started!=admitted || net.server_epoch!=epoch || net.peer!=slot ||
               memcmp(&initial,&net.auth,offsetof(AuthSession,tx_sequence)) ||
               net.auth.tx_sequence<=initial.tx_sequence || net.auth.rx_sequence<=initial.rx_sequence)return 15;
            initial=net.auth;
        }
        puts("AUTH_NATIVE_RENEWAL_LOOPBACK=PASS");fflush(NULL);
    }
    pose.kind=1;pose.sequence=2;if(net_send(&pose,sizeof(pose))!=sizeof(pose))return 7;
    if(net_send("FH6BYE02",8)!=8)return 7;close(net.socket);
    net.server_seen=GetTickCount64()-3001;stop_requested=0;
    if(net_server_live() || !stop_requested)return 8;
    net.auth_expired=FALSE;net.server_seen=GetTickCount64();net.renewal.deadline=GetTickCount64();stop_requested=0;
    if(net_server_live() || !stop_requested)return 9;
    puts("AUTH_NATIVE_TRANSPORT_LOOPBACK=PASS");return 0;
}
