#pragma once
#include <stddef.h>
#include "session/auth_wire.h"
/* Captured two-option native purchase popup. Credits invoke the supplied
 * callback; tokens invoke only the supplied refusal callback. No stock payment
 * callback, OnPurchaseCar, car construction, or save operation is called.
 * Include after image/native_retain/native_release in purchase_native.c.
 * Evidence: confirmation-helpers-fresh.json and popup-contract-fresh.json. */
typedef struct PurchasePopupFunction PurchasePopupFunction;
typedef struct {
    PurchasePopupFunction *(*copy)(PurchasePopupFunction *,void *);
    PurchasePopupFunction *(*move)(PurchasePopupFunction *,void *);
    void (*invoke)(PurchasePopupFunction *);
    const void *(*target_type)(PurchasePopupFunction *);
    void (*destroy)(PurchasePopupFunction *,unsigned char);
    void *(*target)(PurchasePopupFunction *);
} PurchasePopupTable;
struct PurchasePopupFunction {
    const PurchasePopupTable *table;
    void *page;
    void (*callback)(void *);
};
typedef struct {
    PurchasePopupFunction inline_function;
    unsigned char storage[0x38-sizeof(PurchasePopupFunction)];
    PurchasePopupFunction *function;
} PurchasePopupContainer;
_Static_assert(offsetof(PurchasePopupContainer,function)==0x38,"native function layout");
static PurchasePopupFunction *popup_copy(PurchasePopupFunction *source,void *buffer)
{
    PurchasePopupFunction *copy=buffer ? buffer:HeapAlloc(GetProcessHeap(),0,sizeof(*copy));
    if(copy) { *copy=*source;native_retain(copy->page); }
    return copy;
}
static void popup_invoke(PurchasePopupFunction *function)
{ if(function->callback)function->callback(function->page); }
/* The captured helper only uses copy/move/invoke/destroy. Keep the stock
 * opaque target-type result for compatibility; no target<T> query is exposed. */
static const void *popup_target_type(PurchasePopupFunction *function)
{ return ((const void *(*)(void *))(image+0x4DA6EB0))(function); }
static void *popup_target(PurchasePopupFunction *function) { return &function->page; }
static void popup_destroy(PurchasePopupFunction *function,unsigned char free_memory)
{
    native_release(function->page);
    if(free_memory)HeapFree(GetProcessHeap(),0,function);
}
static const PurchasePopupTable popup_table={popup_copy,popup_copy,popup_invoke,
    popup_target_type,popup_destroy,popup_target};
static const struct { uintptr_t rva;unsigned bytes;unsigned char digest[32]; } popup_contracts[]={
    {0x3A51170,2899,{191,159,78,222,173,70,123,200,115,122,171,131,204,201,140,133,232,147,53,183,254,139,37,49,182,156,56,30,106,81,177,16}},
    {0x1821800,169,{179,138,159,180,175,187,9,223,237,174,0,90,149,131,71,212,117,21,205,90,204,55,110,28,74,9,152,94,52,105,51,252}},
    {0x4DA6EB0,16,{10,182,95,151,37,144,254,162,182,194,0,40,22,29,78,227,35,104,223,243,222,204,221,123,130,152,14,84,201,220,140,189}}
};
static int popup_guard(void)
{
    unsigned char bytes[2899],digest[32];
    for(unsigned i=0;i<sizeof(popup_contracts)/sizeof(*popup_contracts);i++) {
        SIZE_T got=0;unsigned count=popup_contracts[i].bytes;
        if(!ReadProcessMemory(GetCurrentProcess(),(void *)(image+popup_contracts[i].rva),bytes,count,&got) || got!=count)return 0;
        auth_sha256(bytes,count,digest);
        if(memcmp(digest,popup_contracts[i].digest,32))return 0;
    }
    return 1;
}
static void popup_init(PurchasePopupContainer *container,void *page,void (*callback)(void *))
{
    memset(container,0,sizeof(*container));
    container->inline_function=(PurchasePopupFunction){&popup_table,page,callback};
    container->function=&container->inline_function;native_retain(page);
}
static int popup_show(void *page,uint32_t credit_price,uint32_t token_price,
                      void (*confirmed)(void *),void (*token_blocked)(void *))
{
    if(!page || !confirmed || !credit_price || credit_price>999999999 || !popup_guard())return 0;
    void *title=NULL;
    /* Exact OnPurchaseCar title lookup: TReference<IDisplayString>, not an
     * AVUI string or AccountString. The direct builder consumes this owned ref. */
    ((void *(*)(void *,void *,uint32_t))(image+0x1821800))(&title,
        (void *)(image+0x6D0AFF0),0xD80B601B);
    if(!title)return 0;
    PurchasePopupContainer credits,tokens;
    popup_init(&credits,page,confirmed);popup_init(&tokens,page,token_blocked);
    /* Captured original call 4D87B73..4D87B96: priceR8, tokensR9,
     * flagArg5, creditsFnArg6, tokensFnArg7. Builder consumes both containers
     * and the owned title reference; its stored copies own their page refs. */
    ((void (*)(void *,void *,uint32_t,uint32_t,unsigned char,void *,void *))
        (image+0x3A51170))(page,&title,credit_price,token_price,0,&credits,&tokens);
    return 1;
}
