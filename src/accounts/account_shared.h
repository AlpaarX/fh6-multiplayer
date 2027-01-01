#pragma once
#include "accounts/account_view.h"
enum { ACCOUNT_SHARED_MAGIC=0x31414346 };
typedef struct {
    uint32_t magic,bytes;
    uint64_t heartbeat,producer;
    AccountView view;
    uint32_t status,error;
    uint64_t applies,credits_reads,name_reads;
} AccountShared;
#ifdef _WIN32
static void account_shared_names(DWORD pid,WCHAR mapping[80],WCHAR mutex[80])
{
    swprintf(mapping,80,L"Local\\FH6MP.Account.1.%lu",pid);
    swprintf(mutex,80,L"Local\\FH6MP.Account.Lock.1.%lu",pid);
}
#endif
