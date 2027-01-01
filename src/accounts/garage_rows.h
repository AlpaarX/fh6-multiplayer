#pragma once
/* UI-thread-only enumeration. The native adapter supplies retained rows and
 * releases every row before returning. Output contains counts, never pointers.
 * This does not alter native collections or grant server ownership. */
#include <stdint.h>
#include <string.h>
enum { GARAGE_ROWS_LIMIT=4096 };
typedef struct {
    int (*context)(void *);
    int (*count)(void *,void *,uint32_t *);
    int (*get)(void *,void *,uint32_t,void **);
    /* 1=real record, 0=excluded/uninspected type, -1=unsupported result. */
    int (*kind)(void *,void *);
    int (*model)(void *,void *,uint32_t *);
    void (*release)(void *,void *);
    void *context_data;
} GarageRowsAPI;
typedef struct { uint32_t total,records,presentation,matching,other; } GarageRowsResult;
static int garage_rows_observe(const GarageRowsAPI *api,void *collection,uint32_t model,GarageRowsResult *out)
{
    GarageRowsResult result={0};uint32_t after=0;
    if(!collection || !model || !api->context(api->context_data) ||
       !api->count(api->context_data,collection,&result.total) || result.total>GARAGE_ROWS_LIMIT)return 0;
    for(uint32_t i=0;i<result.total;i++) {
        void *row=NULL;
        int ok=api->get(api->context_data,collection,i,&row);
        if(!ok || !row) { if(row)api->release(api->context_data,row);return 0; }
        int kind=api->kind(api->context_data,row);uint32_t id=0;
        if(kind==1) {
            ok=api->model(api->context_data,row,&id) && id;
            if(ok) { ++result.records;if(id==model)++result.matching;else ++result.other; }
        } else if(!kind)++result.presentation;
        else ok=0;
        api->release(api->context_data,row);
        if(!ok)return 0;
    }
    if(!api->count(api->context_data,collection,&after) || after!=result.total)return 0;
    *out=result;return 1;
}
