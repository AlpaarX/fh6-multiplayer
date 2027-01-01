#pragma once
/* Catalogue-only explicit Get In Car. Include after gs, gdn and gdp. Every
 * native object used by the delayed popup callback has an independent pin. */
typedef struct {
    LONG references;
    void *page,*row,*source,*donor,*donor_source;
    GarageSelectionCommit selection;
    uint32_t donor_model,donor_id;
    unsigned claimed;
} GarageDeliveryAction;
static int gda_guard(void)
{
#ifdef GARAGE_DELIVERY_ACTIONS_GUARD
    return GARAGE_DELIVERY_ACTIONS_GUARD();
#else
    /* Full live decrypted functions (supported build, PID 545202). */
    static const struct { uintptr_t rva;unsigned bytes;unsigned char sha[32]; } contracts[]={
        {0x4DC5D40,519,{0x69,0x55,0x04,0x51,0x7d,0xf6,0xcb,0x0b,0xc8,0x85,0xc9,0xcb,0x37,0x00,0x08,0x4e,0x38,0x62,0x9b,0xe1,0x72,0xcb,0x0c,0xd1,0xfe,0x27,0x6b,0xb0,0x0e,0xc8,0x0a,0x99}},
        {0x4E80500,87,{0x23,0x38,0xb4,0xea,0x93,0xb5,0xd7,0x52,0x09,0x7d,0xfb,0xaa,0xc6,0xfc,0x2c,0x41,0x38,0x9c,0x2e,0xe6,0x05,0x31,0x53,0x60,0x4c,0x29,0xb4,0x3e,0x6c,0xa0,0xa8,0x22}},
        {0x9A3080,56,{0x81,0x35,0xb8,0x0d,0x3c,0x1d,0x59,0xf2,0x30,0x03,0xbe,0x5f,0x20,0xbc,0x76,0xf2,0x0e,0xdb,0x9e,0x0d,0xc9,0xb5,0x9a,0x16,0xd9,0xce,0xcf,0xf6,0xab,0xcc,0x32,0x10}},
        {0x30B3B70,216,{0xcd,0x70,0x01,0xd5,0x31,0xd4,0x0f,0x32,0xca,0xde,0x1a,0x4e,0x97,0x6c,0xfc,0x46,0xf1,0x80,0x52,0x9f,0xd9,0x05,0x7d,0xc9,0xfd,0x69,0xc0,0x3e,0xdc,0x84,0x55,0x05}},
        {0x30B3440,218,{0x2e,0xf8,0x37,0xd6,0xc1,0x24,0xf4,0x67,0xdc,0xd5,0x33,0xc7,0x72,0xc9,0xfe,0xf3,0x03,0x53,0xec,0x24,0x65,0x3f,0x08,0xe6,0xac,0x40,0x1e,0x4b,0xbf,0xc3,0xea,0x4c}}
    };
    unsigned char bytes[519],digest[32];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++) {
        if(!gdn_read(gf_image+contracts[i].rva,bytes,contracts[i].bytes))return 0;
        auth_sha256(bytes,contracts[i].bytes,digest);
        if(memcmp(digest,contracts[i].sha,32))return 0;
    }
    return gdn_q(gf_image+0x6E252E8)==gf_image+0x30B3B70 &&
        gdn_q(gf_image+0x6E252F0)==gf_image+0x30B3440;
#endif
}
static int gda_source(void *row,uintptr_t kind,void **source)
{
    if(!row || *(uintptr_t *)row!=gf_image+0x6E25248)return 0;
    *source=*(void **)((char *)row+0x60);
    uintptr_t data=*source ? gdn_q((uintptr_t)*source+0xB8):0;
    return *source && *(uintptr_t *)*source==gf_image+kind && data &&
        gdn_q(data)==gf_image+0x6C94A30;
}
static int gda_id(void *row,uint32_t *id)
{
    if(!row || *(uintptr_t *)row!=gf_image+0x6E25248)return 0;
    *id=((uint32_t (*)(void *,const char *))(GARAGE_FILTER_ADDRESS(0x30B3B70)))(
        row,(const char *)(gf_image+0x6480138));
    return *id!=UINT32_MAX;
}
static int gda_current_id(uint32_t *id)
{
    void *profile=((void *(*)(void))(GARAGE_FILTER_ADDRESS(0x4E80500)))();
    if(!profile)return 0;
    *id=((uint32_t (*)(void *))(GARAGE_FILTER_ADDRESS(0x9A3080)))(profile);
    return *id!=UINT32_MAX;
}
static void gda_retain(void *context)
{ InterlockedIncrement(&((GarageDeliveryAction *)context)->references); }
static void gda_release(void *context)
{
    GarageDeliveryAction *action=context;
    if(InterlockedDecrement(&action->references))return;
    gf_release(action->row);gf_release(action->source);
    gf_release(action->donor);gf_release(action->donor_source);
    gf_release(action->page);HeapFree(GetProcessHeap(),0,action);
}
/* Producer mutex held; UI-owner serialization protects the native projection.
 * A refreshed projection may survive only if the same row still denotes the
 * exact captured server instance in the same authenticated session. */
static int gda_member(const GarageDeliveryAction *action,uint64_t now)
{
    if(!filter || filter->updating || filter->page!=action->page ||
       !gf_page_valid(action->page) || !filter->display ||
       *(void **)((char *)action->page+0x4D0)!=filter->display ||
       !gdn_owned(&action->selection,now))return 0;
    void *source=NULL;uint32_t model=0;
    if(!gda_source(action->row,0x6E4A060,&source) || source!=action->source ||
       !gf_model(action->row,&model) || model!=action->selection.model)return 0;
    unsigned matches=0;
    for(unsigned i=0;i<filter->count;i++)if(filter->rows[i]==action->row) {
        if(filter->instances[i].model!=action->selection.model ||
           !auth_equal(filter->instances[i].id,action->selection.instance,16))return 0;
        ++matches;
    }
    if(matches!=1 || applied_ticket.generation!=action->selection.generation ||
       !auth_equal(applied_ticket.session,action->selection.session,16))return 0;
    if(action->donor) {
        uint32_t id=UINT32_MAX;
        if(!gda_source(action->donor,0x6E4A1D8,&source) || source!=action->donor_source ||
           !gf_model(action->donor,&model) || model!=action->donor_model ||
           !gda_id(action->donor,&id) || id!=action->donor_id)return 0;
    }
    return 1;
}
static int gda_choose_donor(GarageDeliveryAction *action)
{
    uint32_t count=0,current=UINT32_MAX;
    if(!filter || !gf_count(filter->original,&count) || !gda_current_id(&current))return 0;
    for(unsigned i=0;i<count;i++) {
        void *row=NULL,*source=NULL;uint32_t model=0,id=UINT32_MAX;
        if(!gf_get(filter->original,i,&row))continue;
        if(!gda_source(row,0x6E4A1D8,&source) || !gf_model(row,&model) ||
           model==action->selection.model || !gda_id(row,&id)) { gf_release(row);continue; }
        if(!action->donor || (action->donor_id==current && id!=current)) {
            gf_retain(source);gf_release(action->donor);gf_release(action->donor_source);
            action->donor=row;action->donor_source=source;action->donor_model=model;action->donor_id=id;
            if(id!=current)return 1;
        } else gf_release(row);
    }
    return action->donor!=NULL;
}
static int gda_activate(void *context,void *page,void *popup)
{
    GarageDeliveryAction *action=context;
    if(!gf_context() || gdp_programmatic || action->claimed || page!=action->page ||
       !popup || *(uintptr_t *)popup!=gf_image+0x70EAF38 ||
       !*((unsigned char *)popup+0x3E1) || !action->donor || !gda_guard())return 0;
    void *choice=((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x50DBE50)))(popup);
    if(!choice || *(uintptr_t *)choice!=gf_image+0x6E285E8 ||
       *(uint32_t *)((char *)choice+0x48)!=0 || !mutex ||
       WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0)return 0;
    uint64_t now=GetTickCount64();int accepted=0;
    if(gda_member(action,now) && gs_serial!=UINT64_MAX) {
        GarageSelectionCommit event=action->selection;
        event.serial=gs_serial+1;event.revision=shared->view.revision;
        if(gdn_arm(&event,action->donor_model,now)) {
            gs_serial=event.serial;shared->committed=event;
            shared->delivery_serial=event.serial;shared->delivery_target=event.model;
            shared->delivery_status=GDN_ARMED;shared->delivery_error=0;
            action->claimed=1;accepted=1;
        }
    }
    ReleaseMutex(mutex);
    if(!accepted)return 0;
    /* Explicit legal local Id is a loading template only. The catalogue row
     * Id is never passed through the ordinary local-SQL popup dispatcher. */
    ((void (*)(void *,void *,uint32_t))(GARAGE_FILTER_ADDRESS(0x4DC5D40)))(
        action->page,action->row,action->donor_id);
    return 1;
}
static int gda_select(void *page,void *row)
{
    void *source=NULL;
    if(!gf_context() || retired || !mutex || !shared || !filter ||
       !gf_page_valid(page) || !gda_guard() || !gda_source(row,0x6E4A060,&source))return 0;
    GarageDeliveryAction *action=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*action));
    if(!action)return 0;
    action->references=1;action->page=page;action->row=row;action->source=source;
    gf_retain(page);gf_retain(row);gf_retain(source);
    int valid=0;
    if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
        if(filter->page==page && !filter->updating) {
            unsigned matches=0;
            for(unsigned i=0;i<filter->count;i++)if(filter->rows[i]==row) {
                action->selection.generation=shared->account.generation;
                action->selection.revision=shared->view.revision;
                action->selection.model=filter->instances[i].model;
                memcpy(action->selection.instance,filter->instances[i].id,16);
                memcpy(action->selection.session,shared->account.session,16);++matches;
            }
            valid=matches==1 && gda_member(action,GetTickCount64());
        }
        ReleaseMutex(mutex);
    }
    if(valid)valid=gda_choose_donor(action);
    if(valid) {
        valid=0;
        if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
            valid=gda_member(action,GetTickCount64());ReleaseMutex(mutex);
        }
    }
    int result=valid && gdp_open(page,action,gda_retain,gda_release,gda_activate);
    gda_release(action);return result;
}
