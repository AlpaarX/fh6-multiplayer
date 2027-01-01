#pragma once
#include "profiles/profile_state.h"
static BOOL private_profile_session(DWORD pid,const unsigned char room[16])
{
    /* Only an absent/empty flag or explicit 0 disables the requirement. A
     * truncated or misspelled value must not silently admit the Xbox profile. */
    char required[8]={0};
    DWORD required_bytes=GetEnvironmentVariableA("FH6MP_REQUIRE_SERVER_PROFILE",required,sizeof(required));
    if(required_bytes && (required_bytes!=1 || (required[0]!='0' && required[0]!='1'))) {
        puts("NETWORK_REFUSED=server-profile-invalid-requirement");return FALSE;
    }
    BOOL strict=required_bytes==1 && required[0]=='1';
    WCHAR name[96];profile_state_name(name,pid);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    if(!mapping) {
        /* Access denied or another inspection failure is not evidence of an
         * Xbox session. Keep ordinary no-provider Solo compatibility only. */
        if(GetLastError()!=ERROR_FILE_NOT_FOUND) {
            puts("NETWORK_REFUSED=server-profile-state-unreadable");return FALSE;
        }
        puts(strict ? "NETWORK_REFUSED=server-profile-required runtime_profile_switch=unimplemented":"PROFILE_SCOPE=xbox-account");return !strict;
    }
    const PrivateProfileState *state=MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(*state));
    BOOL ok=state && state->magic==PROFILE_STATE_MAGIC && state->ready==1 && !memcmp(state->room,room,16);
    if(state)UnmapViewOfFile(state);CloseHandle(mapping);
    puts(ok ? "PROFILE_SCOPE=server-database":"NETWORK_REFUSED=server-profile-room-or-not-loaded runtime_profile_switch=unimplemented");return ok;
}
