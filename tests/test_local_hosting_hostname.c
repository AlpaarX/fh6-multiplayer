/* Isolated native resolver fixture: real worker/API, fake GUI and helper only. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "launcher/server_bookmarks.h"
#include "launcher/server_credentials.h"
static HANDLE child;
static BOOL closing;
static HWND slot_choice;
static LauncherEndpoint chosen={L"localhost",20067};
static unsigned connections,queries,errors;
static void status(const WCHAR *title,const WCHAR *detail) { (void)title;(void)detail; }
static void error(const WCHAR *detail) { (void)detail;++errors; }
static void public_probe_close(void) {}
static int endpoint_current(LauncherEndpoint *out) { *out=chosen;return launcher_endpoint_valid(out); }
#include "launcher/hostname_resolution.h"
static BOOL create_client(BOOL host,BOOL check) { (void)host;(void)check;++connections;return TRUE; }
static void public_status_start(void) { ++queries; }
static int drain(void)
{
    ULONGLONG deadline=GetTickCount64()+4000;
    while(hostname_thread && GetTickCount64()<deadline) { hostname_tick();Sleep(5); }
    return hostname_thread==NULL;
}
#define VERIFY(test) do { if(!(test)) { printf("HOSTNAME_FAILURE line=%u\n",(unsigned)__LINE__);fflush(stdout);ExitProcess(1); } }while(0)
void entry(void)
{
    WSADATA data;VERIFY(!WSAStartup(MAKEWORD(2,2),&data));
    hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);VERIFY(drain());
    VERIFY(connections==1 && hostname_cache.valid && !errors);
    char address[64];VERIFY(hostname_transport(&chosen,address,sizeof(address)) && !strcmp(address,"127.0.0.1"));
    hostname_cache.expires=GetTickCount64()-1;VERIFY(!hostname_transport(&chosen,address,sizeof(address)));
    hostname_cache.expires=GetTickCount64()+60000;
    hostname_begin(HOSTNAME_STATUS);VERIFY(queries==1 && !hostname_thread);
    hostname_cancel();++chosen.port;hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);
    hostname_cancel();VERIFY(drain());VERIFY(connections==1);
    ++chosen.port;hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);
    HANDLE original=hostname_thread;hostname_begin(HOSTNAME_CONNECT);
    VERIFY(hostname_thread==original && hostname_cancelled);VERIFY(drain());VERIFY(connections==1);
    ++chosen.port;hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);
    hostname_mode=1;VERIFY(drain());VERIFY(connections==1);
    ++chosen.port;hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);
    hostname_deadline=GetTickCount64()-1;VERIFY(drain());VERIFY(connections==1);
    ++chosen.port;hostname_begin(HOSTNAME_CONNECT);VERIFY(hostname_thread);
    closing=TRUE;VERIFY(drain());VERIFY(connections==1);closing=FALSE;
    wcscpy(chosen.address,L"127.0.0.1");hostname_begin(HOSTNAME_CONNECT);
    VERIFY(connections==2 && !hostname_thread);
    LauncherEndpoint bad={L"-bad.example",20067};VERIFY(!launcher_endpoint_valid(&bad));
    wcscpy(bad.address,L"bad..example");VERIFY(!launcher_endpoint_valid(&bad));
    wcscpy(bad.address,L"bad.example-");VERIFY(!launcher_endpoint_valid(&bad));
    wcscpy(bad.address,L"Server.Example");VERIFY(launcher_endpoint_valid(&bad));
    LauncherEndpoint lower={L"server.example",20067};VERIFY(launcher_endpoint_equal(&bad,&lower));
    const char *credentials="[authentication]\nserver=localhost\nport=20067\nidentity=11111111111111111111111111111111\nkey=2222222222222222222222222222222222222222222222222222222222222222\n";
    LauncherCredentials values={0};
    VERIFY(launcher_credentials_read(credentials,strlen(credentials),"localhost",20067,&values));
    VERIFY(!launcher_credentials_read(credentials,strlen(credentials),"127.0.0.1",20067,&values));
    printf("HOSTNAME_NATIVE_RESOLVE_CACHE_CANCEL_TIMEOUT_MODE_CLOSE_NO_AUTO_CONNECT=PASS\n");
    WCHAR report_path[2048];VERIFY(GetEnvironmentVariableW(L"FH6MP_HOSTNAME_REPORT",report_path,2048));
    HANDLE report=CreateFileW(report_path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    VERIFY(report!=INVALID_HANDLE_VALUE);const char marker[]="HOSTNAME_NATIVE_RESOLVE_CACHE_CANCEL_TIMEOUT_MODE_CLOSE_NO_AUTO_CONNECT=PASS\n";DWORD written=0;
    VERIFY(WriteFile(report,marker,sizeof(marker)-1,&written,NULL) && written==sizeof(marker)-1);CloseHandle(report);
    fflush(stdout);hostname_detach();WSACleanup();ExitProcess(0);
}
