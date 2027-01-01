/* Exercise the real admission header without a game, provider DLL or Wine. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef int BOOL;
typedef unsigned long DWORD;
typedef int32_t LONG;
typedef wchar_t WCHAR;
typedef void *HANDLE;
#define TRUE 1
#define FALSE 0
#define FILE_MAP_READ 4
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_ACCESS_DENIED 5
static const char *flag;
static unsigned mapping_mode,opens,closes,unmaps;
static DWORD last_error;
static void *view;
static DWORD GetEnvironmentVariableA(const char *name,char *out,DWORD capacity)
{
    assert(!strcmp(name,"FH6MP_REQUIRE_SERVER_PROFILE"));
    if(!flag || !*flag)return 0;
    size_t count=strlen(flag);
    if(count>=capacity)return (DWORD)count+1;
    memcpy(out,flag,count+1);return (DWORD)count;
}
static HANDLE OpenFileMappingW(DWORD access,BOOL inherit,const WCHAR *name)
{
    assert(access==FILE_MAP_READ && !inherit && wcsstr(name,L"FH6PrivateProfile-")!=NULL);
    ++opens;
    if(mapping_mode<2) { last_error=mapping_mode ? ERROR_ACCESS_DENIED:ERROR_FILE_NOT_FOUND;return NULL; }
    return (HANDLE)(uintptr_t)1;
}
static DWORD GetLastError(void) { return last_error; }
static void *MapViewOfFile(HANDLE handle,DWORD access,DWORD high,DWORD low,size_t bytes)
{ assert(handle && access==FILE_MAP_READ && !high && !low && bytes==24);return view; }
static BOOL UnmapViewOfFile(const void *mapped) { assert(mapped==view);++unmaps;return TRUE; }
static BOOL CloseHandle(HANDLE handle) { assert(handle);++closes;return TRUE; }
#include "profiles/profile_session.h"
static void reset(const char *value,unsigned mode,void *mapped)
{ flag=value;mapping_mode=mode;view=mapped;opens=closes=unmaps=0; }
int main(void)
{
    unsigned char room[16],wrong[16];memset(room,0x11,16);memset(wrong,0x22,16);
    const char *optional[]={NULL,"","0"};
    for(unsigned i=0;i<3;i++) {
        reset(optional[i],0,NULL);assert(private_profile_session(42,room));assert(opens==1 && !closes && !unmaps);
        reset(optional[i],1,NULL);assert(!private_profile_session(42,room));assert(opens==1 && !closes && !unmaps);
    }
    reset("1",0,NULL);assert(!private_profile_session(42,room));
    const char *invalid[]={"true","false","01","1x","        ","111111111111111"};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(*invalid);i++) {
        reset(invalid[i],0,NULL);assert(!private_profile_session(42,room));assert(!opens && !closes && !unmaps);
    }
    reset("0",2,NULL);assert(!private_profile_session(42,room));assert(closes==1 && !unmaps);
    PrivateProfileState state={.magic=PROFILE_STATE_MAGIC,.ready=1};memcpy(state.room,room,16);
    const char *flags[]={NULL,"0","1"};
    for(unsigned i=0;i<3;i++) {
        reset(flags[i],2,&state);assert(private_profile_session(42,room));assert(closes==1 && unmaps==1);
        reset(flags[i],2,&state);assert(!private_profile_session(42,wrong));assert(closes==1 && unmaps==1);
    }
    state.ready=0;reset("0",2,&state);assert(!private_profile_session(42,room));assert(closes==1 && unmaps==1);
    state.ready=1;state.magic=0;reset("0",2,&state);assert(!private_profile_session(42,room));assert(closes==1 && unmaps==1);
    puts("PROFILE_ADMISSION_FAILURES_AND_HANDLE_LIFETIMES=PASS");return 0;
}
