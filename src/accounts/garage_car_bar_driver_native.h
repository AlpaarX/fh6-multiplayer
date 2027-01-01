#pragma once
/* Connect the physically sampled, server-granted instance to presentation.
 * The outer pause-image mount opens only with no page mount and closes last. */
static struct {
    uint32_t model,class_id,error;float pi;char stock_uri[256];
    ThumbnailPrivateMount mount;uintptr_t manager_pin;
} gcd;
static int gcd_info(uint32_t model)
{
    if(gcd.model==model)return 1;
    void *data=NULL;GcfIndex *index=NULL;uint32_t count=0;
    if(gcf_state && gcf_ready && !gcf_state->failed) {
        data=gcf_state->data;index=gcf_state->index;count=gcf_state->count;
    } else {data=gcf_cache.data;index=gcf_cache.index;count=gcf_cache.count;}
    if(!data || !index || !count || count>16384)return 0;
    unsigned lo=0,hi=count;
    while(lo<hi) {unsigned mid=lo+(hi-lo)/2;if(index[mid].model<model)lo=mid+1;else hi=mid;}
    if(lo==count || index[lo].model!=model)return 0;
    GarageThumbnailCellLayout layout;
    if(!gtc_layout_model(gf_image,(GarageThumbnailTableRow){(uintptr_t)data,index[lo].index},model,&layout))return 0;
    uintptr_t schema=gdn_q((uintptr_t)data+8),end=gdn_q((uintptr_t)data+16);
    unsigned cls=UINT32_MAX,pi=UINT32_MAX;
    for(unsigned i=0;i<(end-schema)/40;i++) {
        int c=gtc_name(schema+i*40,"classid"),p=gtc_name(schema+i*40,"performanceindex");
        if(c<0 || p<0)return 0;
        if(c) {if(cls!=UINT32_MAX)return 0;cls=i;}
        if(p) {if(pi!=UINT32_MAX)return 0;pi=i;}
    }
    if(cls==UINT32_MAX || pi==UINT32_MAX)return 0;
    unsigned char cc[16],pc[16];uint64_t class_id=0;double performance=0;
    if(!gdn_read(layout.record+(uintptr_t)cls*16,cc,16) ||
       !gdn_read(layout.record+(uintptr_t)pi*16,pc,16) || (cc[0]!=1 && cc[0]!=2) || pc[0]!=3)return 0;
    memcpy(&class_id,cc+8,cc[0]==1 ? 4:8);memcpy(&performance,pc+8,8);
    if(class_id>32 || !(performance>=0 && performance<=1))return 0;
    GarageThumbnailCellString stock;
    if(!gtc_string(layout.record+(uintptr_t)layout.big_column*16,&stock) ||
       !stock.length || stock.length>=sizeof(gcd.stock_uri))return 0;
    gcd.model=model;gcd.class_id=(uint32_t)class_id;gcd.pi=(float)performance;
    memcpy(gcd.stock_uri,stock.text,(size_t)stock.length+1);return 1;
}
static int gcd_close(void)
{
    if(!gcb_idle() || !gct_idle())return 0;
    if(gcd.mount.filesystem && !gpm_close(&gcd.mount))return 0;
    if(gcd.manager_pin) {gpm_ref(gf_image,gcd.manager_pin,0);gcd.manager_pin=0;}
    return 1;
}
static int gcd_idle(void)
{ return gcb_idle() && !gcd.mount.filesystem && !gcd.manager_pin; }
static void gcd_tick(int live,uint64_t now)
{
    const GarageEntry *car=NULL;
    if(live && input->active_car_model && now<input->active_car_deadline &&
       input->active_car_generation==input->account.generation &&
       auth_equal(input->active_car_session,input->account.session,16)) {
        for(unsigned i=0;i<input->view.count;i++)if(input->view.cars[i].model==input->active_car_model &&
            auth_equal(input->view.cars[i].id,input->active_car_instance,16)) {car=input->view.cars+i;break;}
    }
    if(!car) {
        (void)gcb_tick(0,NULL,0,0,NULL);(void)gcd_close();return;
    }
    if(!gcd_info(car->model)) {
        (void)gcb_tick(0,NULL,0,0,NULL);(void)gcd_close();gcd.error=2;return;
    }
    if(gcd.mount.removed && gcb_idle() && gct_idle())(void)gcd_close();
    char uri[256],image_uri[256];memcpy(uri,gcd.stock_uri,strlen(gcd.stock_uri)+1);
    if(gtr_uri(car,image_uri)) {
        if(!gcd.mount.filesystem && !gcd.manager_pin && gct_idle()) {
            uintptr_t manager=gdn_q(gf_image+0xA8AEF68);const char *base=gtr_base();
            if(base && gdn_q(manager)==gf_image+0x6B9B490 && gpm_guard(gf_image)) {
                gpm_ref(gf_image,manager,1);gcd.manager_pin=manager;
                if(!gpm_open_prefix(gf_image,&gcd.mount,base,"game:\\media\\fh6mp_bar\\"))gcd.error=1;
            }
        }
        if(gcd.mount.filesystem && gcd.mount.registered && !gcd.mount.removed && !gcd.mount.error) {
            const char *name=strrchr(image_uri,'\\');
            if(name && snprintf(uri,sizeof(uri),"game:\\media\\fh6mp_bar\\%s",name+1)>=(int)sizeof(uri))return;
        }
    }
    gcb.deadline=input->active_car_deadline;
    if(gcb_tick(1,car,gcd.class_id,gcd.pi,uri))gcd.error=gcd.mount.error ? 1:0;
}
