#pragma once
#include "profiles/snapshot.h"
static void profile_log(const char *,HRESULT);
static WCHAR profile_cache[1024],profile_folder[1200],profile_host[256],profile_route[512];
static WCHAR profile_headers[512];static INTERNET_PORT profile_port;static DWORD profile_flags;
static LONG profile_revision;
static BOOL profile_mkdir(WCHAR *path)
{
    for(WCHAR *p=path+3;*p;p++)if(*p==L'\\' || *p==L'/') {
        WCHAR c=*p;*p=0;BOOL ok=CreateDirectoryW(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;
        DWORD attr=GetFileAttributesW(path);*p=c;
        if(!ok || attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_DIRECTORY) || (attr&FILE_ATTRIBUTE_REPARSE_POINT)) { profile_log("cache-parent-attributes",(HRESULT)attr);return FALSE; }
    }
    return CreateDirectoryW(path,NULL);
}
static BOOL profile_files(unsigned char *data,unsigned *used,unsigned *count,const WCHAR *root,const char *relative,unsigned depth)
{
    if(depth>16)return FALSE;
    DWORD attributes=GetFileAttributesW(root);
    if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) || (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return FALSE;
    WCHAR pattern[1800],wide[512];
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,relative,-1,wide,512))return FALSE;
    swprintf(pattern,1800,L"%ls\\%ls*",root,wide);
    WIN32_FIND_DATAW item;HANDLE find=FindFirstFileW(pattern,&item);
    if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    BOOL ok=TRUE;
    do {
        if(!wcscmp(item.cFileName,L".") || !wcscmp(item.cFileName,L".."))continue;
        if(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) { ok=FALSE;break; }
        char name[512],leaf[512];
        if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,item.cFileName,-1,leaf,512,NULL,NULL) ||
           snprintf(name,sizeof(name),"%s%s",relative,leaf)>=(int)sizeof(name)) { ok=FALSE;break; }
        unsigned length=(unsigned)strlen(name);
        if(!profile_name(name,length)) { ok=FALSE;break; }
        if(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) {
            if(length+1>=sizeof(name)) { ok=FALSE;break; }
            name[length]='/';name[length+1]=0;
            if(!profile_files(data,used,count,root,name,depth+1)) { ok=FALSE;break; }continue;
        }
        uint64_t bytes=((uint64_t)item.nFileSizeHigh<<32)|item.nFileSizeLow;
        if(*count>=PROFILE_FILES || bytes>PROFILE_LIMIT || *used+6+length+bytes>PROFILE_LIMIT) { ok=FALSE;break; }
        WCHAR path[1800];if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide,512)) { ok=FALSE;break; }
        swprintf(path,1800,L"%ls\\%ls",root,wide);
        /* Deny writes/deletes while reading this file. Never accept a partial snapshot. */
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);LARGE_INTEGER size;DWORD got;
        BOOL read=file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) && (uint64_t)size.QuadPart==bytes &&
            ReadFile(file,data+*used+6+length,(DWORD)bytes,&got,NULL) && got==bytes;
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        if(!read) { ok=FALSE;break; }
        data[*used]=(unsigned char)length;data[*used+1]=(unsigned char)(length>>8);profile_put32(data+*used+2,(uint32_t)bytes);
        memcpy(data+*used+6,name,length);*used+=6+length+(unsigned)bytes;++*count;
    }while(FindNextFileW(find,&item));
    if(ok && GetLastError()!=ERROR_NO_MORE_FILES)ok=FALSE;
    FindClose(find);return ok;
}
/* Measurement is not an upload: use directory metadata even when the game's
 * writer holds a file exclusively. Never open or read file contents here. */
static BOOL profile_measure(const WCHAR *root,uint64_t *bytes,unsigned *count,unsigned depth)
{
    if(depth>16 || wcslen(root)+3>=1800)return FALSE;
    DWORD attributes=GetFileAttributesW(root);
    if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) || (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return FALSE;
    WCHAR pattern[1800];swprintf(pattern,1800,L"%ls\\*",root);
    WIN32_FIND_DATAW item;HANDLE find=FindFirstFileW(pattern,&item);
    if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    BOOL ok=TRUE;
    do {
        if(!wcscmp(item.cFileName,L".") || !wcscmp(item.cFileName,L".."))continue;
        if(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) { ok=FALSE;break; }
        if(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) {
            if(wcslen(root)+wcslen(item.cFileName)+2>=1800) { ok=FALSE;break; }
            WCHAR child[1800];swprintf(child,1800,L"%ls\\%ls",root,item.cFileName);
            if(!profile_measure(child,bytes,count,depth+1)) { ok=FALSE;break; }
        }else {
            uint64_t size=((uint64_t)item.nFileSizeHigh<<32)|item.nFileSizeLow;
            if(++*count>PROFILE_FILES || size>INT64_MAX-*bytes) { ok=FALSE;break; }
            *bytes+=size;
        }
    }while(FindNextFileW(find,&item));
    if(ok && GetLastError()!=ERROR_NO_MORE_FILES)ok=FALSE;
    FindClose(find);return ok;
}
static BOOL profile_unpack(const unsigned char *data,unsigned size)
{
    if(!profile_snapshot_valid(data,size))return FALSE;
    /* Each download gets an empty directory; pending local saves are never replaced. */
    swprintf(profile_folder,1200,L"%ls\\run-%lu-%llu",profile_cache,GetCurrentProcessId(),GetTickCount64());
    if(!profile_mkdir(profile_folder))return FALSE;
    unsigned count=profile_u32(data+8),at=12;
    for(unsigned i=0;i<count;i++) {
        unsigned length=profile_u16(data+at),bytes=profile_u32(data+at+2);at+=6;
        char relative[512];memcpy(relative,data+at,length);relative[length]=0;at+=length;
        WCHAR wide[512],path[1800];
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,relative,-1,wide,512))return FALSE;
        swprintf(path,1800,L"%ls\\%ls",profile_folder,wide);
        for(WCHAR *p=path+wcslen(profile_folder)+1;*p;p++)if(*p==L'/')*p=L'\\';
        WCHAR *slash=wcsrchr(path,L'\\');*slash=0;
        BOOL dirs=CreateDirectoryW(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;
        if(!dirs) {
            for(WCHAR *p=path+wcslen(profile_folder)+1;*p;p++)if(*p==L'\\') {
                *p=0;BOOL made=CreateDirectoryW(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;*p=L'\\';if(!made)return FALSE;
            }
            if(!CreateDirectoryW(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return FALSE;
        }
        *slash=L'\\';HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD written;
        BOOL ok=file!=INVALID_HANDLE_VALUE && WriteFile(file,data+at,bytes,&written,NULL) && written==bytes && FlushFileBuffers(file);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);if(!ok)return FALSE;at+=bytes;
    }
    return TRUE;
}
static HRESULT profile_exchange(BOOL upload)
{
    unsigned char *data=HeapAlloc(GetProcessHeap(),0,PROFILE_LIMIT);if(!data)return E_OUTOFMEMORY;
    unsigned size=12,count=0;memcpy(data,"FH6SAVE1",8);profile_put32(data+8,0);
    HRESULT result=(HRESULT)0x89237005;
    if(upload && (!profile_files(data,&size,&count,profile_folder,"",0) || (profile_put32(data+8,count),!profile_snapshot_valid(data,size))))goto done;
    HINTERNET session=WinHttpOpen(L"FH6PrivateProfiles/1",WINHTTP_ACCESS_TYPE_NO_PROXY,NULL,NULL,0);
    if(!session)goto done;
    WinHttpSetTimeouts(session,5000,5000,20000,20000);
    HINTERNET connection=WinHttpConnect(session,profile_host,profile_port,0),request=NULL;
    if(connection)request=WinHttpOpenRequest(connection,upload ? L"PUT":L"GET",profile_route,NULL,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,profile_flags);
    if(request) {
        WCHAR headers[600];swprintf(headers,600,L"%lsIf-Match: %ld\r\n",profile_headers,profile_revision);
        BOOL ok=WinHttpSendRequest(request,headers,(DWORD)-1,upload ? data:NULL,upload ? size:0,upload ? size:0,0) && WinHttpReceiveResponse(request,NULL);
        DWORD code=0,code_size=sizeof(code);WCHAR revision[32]={0};DWORD revision_size=sizeof(revision);
        ok=ok && WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&code,&code_size,NULL) && code==200 &&
            WinHttpQueryHeaders(request,WINHTTP_QUERY_CUSTOM,L"ETag",revision,&revision_size,NULL);
        WCHAR *end=NULL;long next=wcstol(revision,&end,10);
        ok=ok && revision[0] && end && !*end && next>=0 && next<0x7fffffff && (!upload || next==profile_revision+1);
        if(!ok)profile_log("response-headers",HRESULT_FROM_WIN32(GetLastError()));
        if(ok && !upload) {
            unsigned used=0;DWORD got=0;
            do {
                if(used==PROFILE_LIMIT) { ok=FALSE;break; }
                if(!WinHttpReadData(request,data+used,PROFILE_LIMIT-used,&got)) { ok=FALSE;break; }used+=got;
            }while(got);
            if(!ok)profile_log("response-read",HRESULT_FROM_WIN32(GetLastError()));
            if(ok && !profile_unpack(data,used)) { ok=FALSE;profile_log("snapshot-unpack",HRESULT_FROM_WIN32(GetLastError())); }
        }
        if(ok) { profile_revision=next;result=S_OK; }
        else if(code==409)result=(HRESULT)0x89237007;
        WinHttpCloseHandle(request);
    }
    if(connection)WinHttpCloseHandle(connection);WinHttpCloseHandle(session);
done:
    HeapFree(GetProcessHeap(),0,data);return result;
}
typedef struct { uint32_t magic;LONG revision;WCHAR folder[1200]; } ProfilePending;
static HRESULT profile_transfer(BOOL upload)
{
    WCHAR marker[1200];swprintf(marker,1200,L"%ls\\pending-save",profile_cache);
    if(!upload && GetFileAttributesW(marker)!=INVALID_FILE_ATTRIBUTES) {
        ProfilePending pending={0};DWORD got=0;
        HANDLE file=CreateFileW(marker,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
        BOOL ok=file!=INVALID_HANDLE_VALUE && ReadFile(file,&pending,sizeof(pending),&got,NULL) && got==sizeof(pending);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        size_t prefix=wcslen(profile_cache);
        if(!ok || pending.magic!=0x31505346 || pending.revision<0 || pending.folder[1199] ||
           wcsncmp(pending.folder,profile_cache,prefix) || wcsncmp(pending.folder+prefix,L"\\run-",5) ||
           wcschr(pending.folder+prefix+1,L'\\') || wcschr(pending.folder+prefix+1,L'/') || wcsstr(pending.folder,L".."))return E_FAIL;
        lstrcpyW(profile_folder,pending.folder);profile_revision=pending.revision;
        HRESULT recovered=profile_transfer(TRUE);if(FAILED(recovered))return recovered;
        profile_log("recovered-pending-upload",S_OK);
    }
    if(upload) {
        ProfilePending pending={.magic=0x31505346,.revision=profile_revision};lstrcpynW(pending.folder,profile_folder,1200);
        WCHAR temporary[1220];swprintf(temporary,1220,L"%ls.tmp-%lu",marker,GetCurrentProcessId());
        HANDLE file=CreateFileW(temporary,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL);DWORD written;
        BOOL ok=file!=INVALID_HANDLE_VALUE && WriteFile(file,&pending,sizeof(pending),&written,NULL) && written==sizeof(pending) && FlushFileBuffers(file);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        if(!ok || !MoveFileExW(temporary,marker,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return E_FAIL;
    }
    HRESULT result=profile_exchange(upload);
    if(upload && SUCCEEDED(result) && !DeleteFileW(marker))return E_FAIL;
    return result;
}
