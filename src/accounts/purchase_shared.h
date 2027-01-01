#pragma once
#include "accounts/purchase_wire.h"
enum { PURCHASE_SHARED_MAGIC=0x50555231,PURCHASE_SHARED_TTL=2000 };
enum { PURCHASE_IDLE=0,PURCHASE_QUOTING=1,PURCHASE_READY=2,PURCHASE_PENDING=3,
       PURCHASE_COMMITTED=4,PURCHASE_REFUSED=5,PURCHASE_UNAVAILABLE=6 };
typedef struct {
    uint32_t model;
    uint64_t submit;
    PurchaseQuote consent;
    PurchasePaint paint;
} PurchaseNativeInput;
typedef struct {
    uint32_t magic,bytes,enabled,producer;
    uint64_t heartbeat;
    AccountView account;
    PurchaseQuote quote;
    PurchaseIntent intent;
    uint32_t phase,error;
    PurchaseNativeInput native;
    uint32_t native_status,native_error;
    uint64_t acknowledged_submit;
    uint32_t paint_supported;
} PurchaseShared;
#ifdef _WIN32
static void purchase_shared_names(DWORD pid,WCHAR mapping[96],WCHAR mutex[96])
{
    swprintf(mapping,96,L"Local\\FH6MP.Purchase.1.%lu",pid);
    swprintf(mutex,96,L"Local\\FH6MP.Purchase.Lock.1.%lu",pid);
}
#endif
