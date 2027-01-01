#pragma once
#define PROFILE_STATE_MAGIC 0x31504636u
typedef struct { uint32_t magic;volatile LONG ready;unsigned char room[16]; } PrivateProfileState;
static void profile_state_name(WCHAR name[96],DWORD pid)
{ swprintf(name,96,L"Local\\FH6PrivateProfile-%lu",pid); }
