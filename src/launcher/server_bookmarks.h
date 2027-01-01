#pragma once
#include <wchar.h>
#include <stddef.h>
#define LAUNCHER_SAVED_LIMIT 8
#define LAUNCHER_ADDRESS_LIMIT 64
typedef struct { wchar_t address[LAUNCHER_ADDRESS_LIMIT];unsigned short port; } LauncherEndpoint;
typedef struct { LauncherEndpoint items[LAUNCHER_SAVED_LIMIT];unsigned count; } LauncherEndpoints;
static int launcher_endpoint_equal(const LauncherEndpoint *a,const LauncherEndpoint *b)
{ if(a->port!=b->port)return 0;
    for(unsigned i=0;i<LAUNCHER_ADDRESS_LIMIT;i++) {
        wchar_t left=a->address[i],right=b->address[i];
        if(left>='A' && left<='Z')left+=32;if(right>='A' && right<='Z')right+=32;
        if(left!=right)return 0;if(!left)return 1;
    }
    return 0; }
static int launcher_endpoint_valid(const LauncherEndpoint *e)
{
    size_t n=0,label=0;if(!e->port)return 0;
    for(;n<LAUNCHER_ADDRESS_LIMIT && e->address[n];n++) {
        wchar_t c=e->address[n];
        if(c=='.') {
            if(!label || e->address[n-1]=='-')return 0;label=0;
        } else {
            if(!((c>='0' && c<='9') || (c>='a' && c<='z') || (c>='A' && c<='Z') || c=='-') || (!label && c=='-'))return 0;
            if(++label>63)return 0;
        }
    }
    return n>0 && n<LAUNCHER_ADDRESS_LIMIT && label>0 && e->address[n-1]!='-';
}
static int launcher_endpoints_find(const LauncherEndpoints *list,const LauncherEndpoint *endpoint)
{
    for(unsigned i=0;i<list->count;i++)if(launcher_endpoint_equal(&list->items[i],endpoint))return (int)i;
    return -1;
}
static int launcher_endpoints_add(LauncherEndpoints *list,const LauncherEndpoint *endpoint,int recent)
{
    if(!launcher_endpoint_valid(endpoint))return 0;
    int index=launcher_endpoints_find(list,endpoint);
    if(index>=0 && !recent)return 1;
    if(index<0 && list->count==LAUNCHER_SAVED_LIMIT && !recent)return 0;
    if(index>=0) {
        for(unsigned i=(unsigned)index;i+1<list->count;i++)list->items[i]=list->items[i+1];
        --list->count;
    }
    if(recent) {
        if(list->count<LAUNCHER_SAVED_LIMIT)++list->count;
        for(unsigned i=list->count-1;i>0;i--)list->items[i]=list->items[i-1];
        list->items[0]=*endpoint;
    } else list->items[list->count++]=*endpoint;
    return 1;
}
static void launcher_endpoints_remove(LauncherEndpoints *list,const LauncherEndpoint *endpoint)
{
    int index=launcher_endpoints_find(list,endpoint);if(index<0)return;
    for(unsigned i=(unsigned)index;i+1<list->count;i++)list->items[i]=list->items[i+1];
    --list->count;
}
