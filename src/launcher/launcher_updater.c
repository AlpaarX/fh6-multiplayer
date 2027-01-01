/* Stable Windows entry point. Only signed immutable releases become current.
 * It never attaches to the game, changes settings, or stops a helper. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "build/update_public_key.h"

static WCHAR root[1600],config[1800],state[1800],base_url[1800];
static HWND progress;
static ULONGLONG deadline;
static void note(const WCHAR *text) { if(progress) { SetWindowTextW(progress,text);UpdateWindow(progress); } }
static BOOL hex64(const WCHAR *s)
{
    if(wcslen(s)!=64)return FALSE;
    for(unsigned i=0;i<64;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return FALSE;
    return TRUE;
}
/* BCryptHash requires an algorithm handle on Windows (not a pseudo handle). */
static BOOL sha(const void *bytes,ULONG size,unsigned char out[32])
{
    BCRYPT_ALG_HANDLE algorithm=NULL;BOOL ok=FALSE;
    if(!BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0)) {
        ok=BCryptHash(algorithm,NULL,0,(PUCHAR)bytes,size,out,32)==0;
        BCryptCloseAlgorithmProvider(algorithm,0);
    }
    return ok;
}
static BOOL signature_valid(const void *bytes,ULONG size,const unsigned char *signature,ULONG length)
{
    if(length!=256)return FALSE;
    struct { BCRYPT_RSAKEY_BLOB header;unsigned char exponent[3],modulus[256]; } blob;
    memset(&blob,0,sizeof(blob));blob.header.Magic=BCRYPT_RSAPUBLIC_MAGIC;blob.header.BitLength=2048;
    blob.header.cbPublicExp=3;blob.header.cbModulus=256;blob.exponent[0]=1;blob.exponent[2]=1;
    memcpy(blob.modulus,publisher_modulus,256);
    BCRYPT_ALG_HANDLE algorithm=NULL;BCRYPT_KEY_HANDLE key=NULL;unsigned char hash[32];BOOL ok=FALSE;
    if(sha(bytes,size,hash) && !BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_RSA_ALGORITHM,NULL,0) &&
       !BCryptImportKeyPair(algorithm,NULL,BCRYPT_RSAPUBLIC_BLOB,&key,(PUCHAR)&blob, sizeof(BCRYPT_RSAKEY_BLOB)+3+256,0)) {
        BCRYPT_PKCS1_PADDING_INFO padding={BCRYPT_SHA256_ALGORITHM};
        ok=BCryptVerifySignature(key,&padding,hash,32,(PUCHAR)signature,length,BCRYPT_PAD_PKCS1)==0;
    }
    if(key)BCryptDestroyKey(key);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);return ok;
}
static BOOL fetch(const WCHAR *relative,unsigned char **bytes,DWORD *length,DWORD limit)
{
    WCHAR url[2300],host[256],path[2048];swprintf(url,2300,L"%ls/%ls",base_url,relative);
    URL_COMPONENTS parts={.dwStructSize=sizeof(parts),.lpszHostName=host,.dwHostNameLength=256,.lpszUrlPath=path,.dwUrlPathLength=2048};
    if(!WinHttpCrackUrl(url,0,0,&parts) || (parts.nScheme!=INTERNET_SCHEME_HTTP && parts.nScheme!=INTERNET_SCHEME_HTTPS))return FALSE;
    HINTERNET session=WinHttpOpen(L"FH6MP Updater/1",WINHTTP_ACCESS_TYPE_NO_PROXY,NULL,NULL,0),connection=NULL,request=NULL;
    BOOL ok=FALSE;unsigned char *data=NULL;DWORD used=0;
    if(!session)goto done;
    WinHttpSetTimeouts(session,1500,1500,1500,2000);
    connection=WinHttpConnect(session,host,parts.nPort,0);if(!connection)goto done;
    request=WinHttpOpenRequest(connection,L"GET",path,NULL,NULL,NULL,parts.nScheme==INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE:0);
    if(!request)goto done;
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect));
    if(!WinHttpSendRequest(request,NULL,0,NULL,0,0,0) || !WinHttpReceiveResponse(request,NULL))goto done;
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&size,NULL) || status!=200)goto done;
    data=HeapAlloc(GetProcessHeap(),0,limit+1);if(!data)goto done;
    for(;;) {
        DWORD got=0;
        if(GetTickCount64()>deadline || !WinHttpReadData(request,data+used,limit+1-used,&got))goto done;
        if(!got)break;used+=got;if(used>limit)goto done;
    }
    *bytes=data;*length=used;data=NULL;ok=TRUE;
 done:
    if(data)HeapFree(GetProcessHeap(),0,data);
    if(request)WinHttpCloseHandle(request);if(connection)WinHttpCloseHandle(connection);if(session)WinHttpCloseHandle(session);return ok;
}
static BOOL write_file(const WCHAR *path,const void *bytes,DWORD length)
{
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
    DWORD wrote=0;BOOL ok=WriteFile(file,bytes,length,&wrote,NULL) && wrote==length && FlushFileBuffers(file);CloseHandle(file);return ok;
}
static BOOL file_matches(const WCHAR *path,const WCHAR *expected,DWORD expected_size)
{
    if(!hex64(expected) || !expected_size || expected_size>16*1024*1024)return FALSE;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
    DWORD size=GetFileSize(file,NULL),got=0;unsigned char *data=NULL;BOOL ok=FALSE;
    if(size!=expected_size)goto done;
    data=HeapAlloc(GetProcessHeap(),0,size);if(!data)goto done;
    if(ReadFile(file,data,size,&got,NULL) && got==size) {
        unsigned char hash[32];WCHAR hex[65];if(sha(data,size,hash)) {
            for(unsigned i=0;i<32;i++)swprintf(hex+i*2,3,L"%02x",hash[i]);ok=!wcscmp(hex,expected);
        }
    }
 done:
    if(data)HeapFree(GetProcessHeap(),0,data);CloseHandle(file);return ok;
}
static BOOL release_valid(const WCHAR *folder,const WCHAR *version)
{
    WCHAR manifest[2000],sigpath[2000];swprintf(manifest,2000,L"%ls\\release.ini",folder);swprintf(sigpath,2000,L"%ls\\release.sig",folder);
    HANDLE f=CreateFileW(manifest,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return FALSE;
    unsigned char bytes[4096],sig[256];DWORD size=GetFileSize(f,NULL),got=0;
    BOOL ok=size && size<sizeof(bytes) && ReadFile(f,bytes,size,&got,NULL) && got==size;CloseHandle(f);if(!ok)return FALSE;
    f=CreateFileW(sigpath,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);if(f==INVALID_HANDLE_VALUE)return FALSE;
    ok=GetFileSize(f,NULL)==256 && ReadFile(f,sig,256,&got,NULL) && got==256;CloseHandle(f);
    if(!ok || !signature_valid(bytes,size,sig,256))return FALSE;
    WCHAR actual[80];GetPrivateProfileStringW(L"release",L"version",L"",actual,80,manifest);
    if(wcscmp(actual,version) || !hex64(actual))return FALSE;
    const WCHAR *names[]={L"launcher-ui.exe",L"fh6-client.exe"};
    for(unsigned i=0;i<2;i++) {
        WCHAR path[2000],hash[80];swprintf(path,2000,L"%ls\\%ls",folder,names[i]);
        GetPrivateProfileStringW(names[i],L"sha256",L"",hash,80,manifest);
        DWORD length=GetPrivateProfileIntW(names[i],L"size",0,manifest);
        if(!file_matches(path,hash,length))return FALSE;
    }
    return TRUE;
}
static BOOL update(WCHAR version[80])
{
    unsigned char *manifest=NULL,*sig=NULL;DWORD size=0,sigsize=0;BOOL ok=FALSE;
    if(!fetch(L"latest.ini",&manifest,&size,4095) || !size ||
       !fetch(L"latest.sig",&sig,&sigsize,256) || !signature_valid(manifest,size,sig,sigsize))goto done;
    WCHAR temp[2000];swprintf(temp,2000,L"%ls\\update-manifest.tmp",root);
    if(!write_file(temp,manifest,size))goto done;
    WCHAR remote[80];GetPrivateProfileStringW(L"release",L"version",L"",remote,80,temp);
    if(!hex64(remote)) { DeleteFileW(temp);goto done; }
    WCHAR folder[2000];swprintf(folder,2000,L"%ls\\releases\\%ls",root,remote);
    if(release_valid(folder,remote)) { lstrcpyW(version,remote);DeleteFileW(temp);ok=TRUE;goto done; }
    note(L"Forza Multiplayer — downloading update...");CreateDirectoryW(folder,NULL);
    const WCHAR *names[]={L"launcher-ui.exe",L"fh6-client.exe"};
    for(unsigned i=0;i<2;i++) {
        WCHAR hash[80],path[2200],part[2200],route[200];unsigned char *data=NULL;DWORD count=0;
        GetPrivateProfileStringW(names[i],L"sha256",L"",hash,80,temp);
        DWORD length=GetPrivateProfileIntW(names[i],L"size",0,temp);
        if(!hex64(hash)||!length||length>16*1024*1024)goto failed;
        swprintf(route,200,L"releases/%ls/%ls",remote,names[i]);
        if(!fetch(route,&data,&count,length))goto failed;
        swprintf(path,2200,L"%ls\\%ls",folder,names[i]);swprintf(part,2200,L"%ls.part",path);
        BOOL saved=count==length && write_file(part,data,count) && file_matches(part,hash,length);
        HeapFree(GetProcessHeap(),0,data);
        if(!saved || !MoveFileExW(part,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) { DeleteFileW(part);goto failed; }
    }
    WCHAR destination[2200];swprintf(destination,2200,L"%ls\\release.ini",folder);
    if(!write_file(destination,manifest,size))goto failed;
    swprintf(destination,2200,L"%ls\\release.sig",folder);if(!write_file(destination,sig,sigsize))goto failed;
    if(release_valid(folder,remote)) { lstrcpyW(version,remote);ok=TRUE; }
 failed:
    DeleteFileW(temp);
 done:
    if(manifest)HeapFree(GetProcessHeap(),0,manifest);if(sig)HeapFree(GetProcessHeap(),0,sig);return ok;
}
void entry(void)
{
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    BOOL fixture=argc==3 && !wcscmp(argv[1],L"--update-fixture");
    if(argc==3 && !wcscmp(argv[1],L"--wait")) {
        HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,wcstoul(argv[2],NULL,10));
        if(parent) { DWORD result=WaitForSingleObject(parent,15000);CloseHandle(parent);if(result!=WAIT_OBJECT_0)ExitProcess(2); }
    }
    HWND existing=fixture ? NULL:FindWindowW(L"FH6MultiplayerLauncher",L"Forza Multiplayer");
    if(existing) { ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);ExitProcess(0); }
    HANDLE lock=CreateMutexW(NULL,TRUE,L"Local\\FH6MPUpdater");if(!lock || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(0);
    GetModuleFileNameW(NULL,root,1600);WCHAR *slash=wcsrchr(root,L'\\');if(!slash)ExitProcess(1);*slash=0;
    if(fixture) { if(wcslen(argv[2])>=1600)ExitProcess(1);lstrcpyW(root,argv[2]); }
    swprintf(config,1800,L"%ls\\launcher.ini",root);swprintf(state,1800,L"%ls\\update-state.ini",root);
    WCHAR releases[1800];swprintf(releases,1800,L"%ls\\releases",root);CreateDirectoryW(releases,NULL);
    WCHAR current[80],previous[80];GetPrivateProfileStringW(L"update",L"current",L"",current,80,state);
    lstrcpyW(previous,current);
    GetPrivateProfileStringW(L"launcher",L"update_url",L"",base_url,1800,config);
    if(!fixture)progress=CreateWindowExW(WS_EX_TOPMOST,L"STATIC",L"Forza Multiplayer — checking for updates...",WS_POPUP|WS_BORDER|WS_VISIBLE|SS_CENTER,200,200,520,55,NULL,NULL,GetModuleHandleW(NULL),NULL);
    deadline=GetTickCount64()+15000;
    BOOL updated=base_url[0] && update(current);
    WCHAR folder[2000];swprintf(folder,2000,L"%ls\\releases\\%ls",root,current);
    if(!hex64(current) || !release_valid(folder,current)) {
        if(fixture)ExitProcess(1);
        MessageBoxW(NULL,L"No complete launcher release is available. Connect to the host PC and open the launcher again, or extract the starter ZIP again.",L"Forza Multiplayer",MB_OK|MB_ICONERROR);ExitProcess(1);
    }
    /* Persist only after all signed hashes pass. Previous release remains intact. */
    if(updated)WritePrivateProfileStringW(L"update",L"current",current,state);
    if(fixture)ExitProcess(updated ? 0:3);
    WCHAR logs[1800],exe[2200],command[2300],self[1800];swprintf(logs,1800,L"%ls\\logs",root);
    swprintf(self,1800,L"%ls\\ForzaMultiplayer.exe",root);
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",config);SetEnvironmentVariableW(L"FH6MP_LOG_PATH",logs);
    SetEnvironmentVariableW(L"FH6MP_UPDATER_PATH",self);SetEnvironmentVariableW(L"FH6MP_RELEASE",current);
    SetEnvironmentVariableW(L"FH6MP_UPDATE_RESULT",!updated ? L"Host unavailable or update rejected; using installed release.":wcscmp(previous,current) ? L"Updated to the host's latest release.":L"Launcher is up to date.");
    swprintf(exe,2200,L"%ls\\launcher-ui.exe",folder);swprintf(command,2300,L"\"%ls\"",exe);
    STARTUPINFOW startup={.cb=sizeof(startup)};PROCESS_INFORMATION child={0};
    note(L"Forza Multiplayer — opening launcher...");
    BOOL launched=CreateProcessW(exe,command,NULL,NULL,FALSE,0,NULL,folder,&startup,&child);
    if(launched) { WaitForInputIdle(child.hProcess,10000);CloseHandle(child.hThread);CloseHandle(child.hProcess); }
    else MessageBoxW(NULL,L"The launcher could not start. The installed release was kept; try reopening it.",L"Forza Multiplayer",MB_OK|MB_ICONERROR);
    if(progress)DestroyWindow(progress);ReleaseMutex(lock);CloseHandle(lock);ExitProcess(launched ? 0:1);
}
