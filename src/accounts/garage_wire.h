#pragma once
/* Server inventory is presentation data; only car-use authorization admits a
 * vehicle. Assemble a complete immutable revision before publishing any rows. */
#include "session/auth_wire.h"
enum { GARAGE_PAGE=50,GARAGE_PAINT_PAGE=36,GARAGE_LIMIT=4096,GARAGE_REQUEST_BYTES=36,GARAGE_HEADER_BYTES=64,GARAGE_TTL=2000 };
typedef struct { unsigned char id[16];uint32_t model,paint_kind,paint_index; } GarageEntry;
_Static_assert(sizeof(GarageEntry)==28,"garage entry paint layout");
typedef struct {
    unsigned active,pending,valid,working,status,paint_supported;
    uint32_t count,building_count,building_total,pending_cursor;
    uint64_t revision,building_revision,floor,pending_revision,deadline;
    unsigned char session[16],nonce[16];
    GarageEntry cars[GARAGE_LIMIT],building[GARAGE_LIMIT];
} GarageView;
static void garage_view_begin(GarageView *g,const unsigned char session[16])
{ memset(g,0,sizeof(*g));if(auth_nonzero(session,16)) { memcpy(g->session,session,16);g->active=1; } }
static void garage_view_leave(GarageView *g) { auth_erase(g,sizeof(*g)); }
static void garage_view_paint(GarageView *g,int supported)
{
    if(g->paint_supported!=(unsigned)!!supported) {
        g->paint_supported=!!supported;g->pending=g->valid=g->working=0;
    }
}
static int garage_view_current(const GarageView *g,const unsigned char session[16],uint64_t now)
{ return g->active && g->valid && now<g->deadline && auth_equal(g->session,session,16); }
static int garage_view_owns_model(const GarageView *g,const unsigned char session[16],uint64_t now,uint32_t model)
{
    if(!model || !garage_view_current(g,session,now))return 0;
    for(unsigned i=0;i<g->count;i++)if(g->cars[i].model==model)return 1;
    return 0;
}
static int garage_wire_request(GarageView *g,const unsigned char nonce[16],unsigned char out[GARAGE_REQUEST_BYTES])
{
    if(!g->active || !auth_nonzero(nonce,16))return 0;
    if(!g->pending) {
        g->pending_revision=g->working ? g->building_revision:g->valid ? g->revision:UINT64_MAX;
        g->pending_cursor=g->working ? g->building_count:0;
        memcpy(g->nonce,nonce,16);g->pending=1;
    }
    memcpy(out,g->paint_supported ? "FH6GIQ02":"FH6GIQ01",8);memcpy(out+8,g->nonce,16);
    auth_put64(out+24,g->pending_revision);auth_put32(out+32,g->pending_cursor);return 1;
}
static int garage_wire_receive(GarageView *g,const void *input,unsigned bytes,uint64_t now)
{
    const unsigned char *raw=input;
    unsigned page_size=g->paint_supported ? GARAGE_PAINT_PAGE:GARAGE_PAGE,row_bytes=g->paint_supported ? 28:20;
    if(!g->active || !g->pending || bytes<GARAGE_HEADER_BYTES || memcmp(raw,g->paint_supported ? "FH6GIV02":"FH6GIV01",8) ||
       !auth_equal(raw+8,g->session,16) || !auth_equal(raw+24,g->nonce,16) || now>UINT64_MAX-GARAGE_TTL)return 0;
    uint64_t revision=auth_u64(raw+40);uint32_t cursor=auth_u32(raw+48),total=auth_u32(raw+52);
    uint32_t count=auth_u32(raw+56),status=auth_u32(raw+60);
    if(revision>INT64_MAX || cursor!=g->pending_cursor || cursor>GARAGE_LIMIT || total>GARAGE_LIMIT ||
       count>page_size || bytes!=GARAGE_HEADER_BYTES+count*row_bytes ||
       (status!=0 && status!=304 && status!=409 && status!=413 && status!=503) || (status && count))return 0;
    if(status==413 || status==503) {
        g->pending=g->valid=g->working=0;g->status=status;return 1;
    }
    if(revision<g->floor)return 0;
    if(status==409) {
        g->floor=revision;g->pending=g->valid=g->working=0;g->status=status;return 1;
    }
    if(status==304) {
        if(!g->valid || g->working || cursor || total!=g->count || revision!=g->revision || revision!=g->pending_revision)return 0;
        g->pending=0;g->status=0;g->deadline=now+GARAGE_TTL;return 1;
    }
    if(cursor>total || count!=(total-cursor>page_size ? page_size:total-cursor) ||
       (g->pending_revision!=UINT64_MAX && revision!=g->pending_revision))return 0;
    if(cursor && (!g->working || g->building_count!=cursor || g->building_total!=total || g->building_revision!=revision))return 0;
    GarageEntry page[GARAGE_PAGE]={0};
    const unsigned char *previous=cursor ? g->building[cursor-1].id:NULL;
    for(unsigned i=0;i<count;i++) {
        const unsigned char *row=raw+GARAGE_HEADER_BYTES+i*row_bytes;
        uint32_t model=auth_u32(row+16);
        if(!model || !auth_nonzero(row,16) || (previous && memcmp(previous,row,16)>=0))return 0;
        memcpy(page[i].id,row,16);page[i].model=model;previous=page[i].id;
        if(g->paint_supported) {
            page[i].paint_kind=auth_u32(row+20);page[i].paint_index=auth_u32(row+24);
            if(page[i].paint_kind>1 || page[i].paint_index>65535 || (!page[i].paint_kind && page[i].paint_index))return 0;
        }
    }
    if(!cursor) { g->building_revision=revision;g->building_total=total;g->building_count=0;g->working=1; }
    if(count)memcpy(g->building+cursor,page,count*sizeof(GarageEntry));
    g->building_count=cursor+count;g->floor=revision;g->pending=0;g->status=0;
    if(g->building_count==total) {
        if(total)memcpy(g->cars,g->building,total*sizeof(GarageEntry));
        g->count=total;g->revision=revision;g->valid=1;g->working=0;g->deadline=now+GARAGE_TTL;
    }
    return 1;
}
