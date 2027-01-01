#include "audio/audio_request_prototype.h"
#define AUDIO_AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))

void SPAWN_ABI audio_request_release(AudioRequestRef *reference)
{
    if(!reference)return;
    void *control=reference->control;
    reference->data=reference->control=0;
    if(!control)return;
    if(__atomic_sub_fetch(&AUDIO_AT(control,uint32_t,8),1,__ATOMIC_ACQ_REL)==0) {
        ((SpDestroy)AUDIO_AT(AUDIO_AT(control,void *,0),void *,0))(control);
        if(__atomic_sub_fetch(&AUDIO_AT(control,uint32_t,12),1,__ATOMIC_ACQ_REL)==0)
            ((SpDestroy)AUDIO_AT(AUDIO_AT(control,void *,0),void *,8))(control);
    }
}

int SPAWN_ABI audio_request_prepare(void *owner,const AudioRequestApi *api,
                                   const AudioRequestOptions *options,AudioRequestRef *out)
{
    if(!owner || !api || !options || !out || out->data || out->control ||
       !api->vehicle_vtable || !api->physics_vtable || !api->request_control_vtable ||
       !api->allocate || !api->assign || !api->destroy_string || !api->construct)return 1;
    /* This prototype may only target an existing no-driver proxy. */
    if(AUDIO_AT(owner,uint64_t,0)!=api->vehicle_vtable || AUDIO_AT(owner,uint32_t,0x78e8)!=7)return 2;
    void *info=AUDIO_AT(owner,void *,0x2e0),*physics=AUDIO_AT(owner,void *,0x7740);
    if(!info || AUDIO_AT(info,uint32_t,0x6b4)!=7 || !physics ||
       AUDIO_AT(physics,uint64_t,0)!=api->physics_vtable)return 3;
    uint32_t id=AUDIO_AT(info,uint32_t,0);
    uint64_t length=AUDIO_AT(info,uint64_t,0x320),capacity=AUDIO_AT(info,uint64_t,0x328);
    if(!id || id>1000000 || !length || length>=64 || length>capacity)return 4;
    const char *model=capacity<=15 ? (const char *)info+0x310:AUDIO_AT(info,const char *,0x310);
    if(!model)return 4;
    for(unsigned i=0;i<length;i++) {
        char ch=model[i];
        if(!((ch>='A' && ch<='Z') || (ch>='a' && ch<='z') || (ch>='0' && ch<='9') || ch=='_'))return 4;
    }
    if(length>=4 && model[0]=='N' && model[1]=='U' && model[2]=='L' && model[3]=='_')return 4;
    if(!options->audio_id || !options->instance_name || !options->instance_name_bytes ||
       options->instance_name_bytes>96 || options->variation < -1 || options->variation > 1 ||
       options->high_detail>1 || options->engine_running>1 || options->motor_kind>1 ||
       options->special_car>1 || options->option_26d6>1 || options->option_230>1)return 5;
    /* Existing/pending audio needs its own ownership transition; never replace
     * another request or audio instance through this preparation-only path. */
    const unsigned empty_fields[]={0x8200,0x8208,0x8210,0x8228,0x8230,0x8238,0x8240};
    for(unsigned i=0;i<sizeof(empty_fields)/sizeof(empty_fields[0]);i++)
        if(AUDIO_AT(owner,uint64_t,empty_fields[i]))return 6;
    /* The car constructor always creates an event shared object at 8218 and
     * a default resource at 8248. Neither is an active sound instance. */
    const unsigned base_fields[]={0x8218,0x8248};
    const uint64_t base_tables[]={api->event_control_vtable,api->resource_control_vtable};
    for(unsigned i=0;i<2;i++) {
        void *data=AUDIO_AT(owner,void *,base_fields[i]),*control=AUDIO_AT(owner,void *,base_fields[i]+8);
        if(!data && !control)continue;
        if(!control || data!=(unsigned char *)control+16 || !base_tables[i] ||
           AUDIO_AT(control,uint64_t,0)!=base_tables[i] ||
           !__atomic_load_n(&AUDIO_AT(control,uint32_t,8),__ATOMIC_ACQUIRE))return 6;
    }

    _Alignas(16) unsigned char description[AUDIO_REQUEST_DATA_BYTES]={0};
    AUDIO_AT(description,uint64_t,0)=options->audio_id;
    for(unsigned i=0;i<8;i++)description[8+i]=AUDIO_AT(info,unsigned char,0x304+i);
    AUDIO_AT(description,uint64_t,0x28)=15;
    AUDIO_AT(description,uint64_t,0x560)=15;
    int error=7;
    if(api->assign(description+0x10,model,length)!=description+0x10)goto done;
    if(api->assign(description+0x548,options->instance_name,options->instance_name_bytes)!=description+0x548)goto done;
    AUDIO_AT(description,uint32_t,0x30)=id;
    AUDIO_AT(description,uint32_t,0x34)=AUDIO_AT(owner,uint32_t,0x2e8);
    AUDIO_AT(description,void *,0x38)=physics;
    for(unsigned i=0;i<0x194;i++)description[0x40+i]=AUDIO_AT(info,unsigned char,0xc+i);
    for(unsigned i=0;i<0x190;i++) {
        description[0x1d4+i]=AUDIO_AT(owner,unsigned char,0x7420+i);
        description[0x364+i]=AUDIO_AT(owner,unsigned char,0x75b0+i);
    }
    for(unsigned i=0;i<10;i++)description[0x528+i]=options->configuration[i];
    /* Diagnostic control: native player audio profile and matching local bank
     * configuration, on a standalone emitter. This selects audio templates only;
     * retained vehicle and descriptor remain no-driver role7. Native profile1
     * loaded bank references but never produced sampler output in live captures. */
    AUDIO_AT(description,uint32_t,0x534)=AUDIO_REQUEST_RENDER_STANDALONE;
    AUDIO_AT(description,uint32_t,0x538)=AUDIO_AT(owner,uint32_t,0x2ec);
    description[0x53c]=AUDIO_AT(owner,unsigned char,0x90fc);
    description[0x53d]=(unsigned char)options->variation;
    description[0x53e]=options->high_detail;
    description[0x53f]=options->engine_running;
    description[0x540]=options->motor_kind;
    description[0x541]=options->special_car;
    description[0x542]=options->option_26d6;
    description[0x543]=options->option_230;
    void *control=api->allocate(AUDIO_REQUEST_ALLOCATION_BYTES);
    if(!control) { error=8;goto done; }
    AUDIO_AT(control,uint64_t,0)=api->request_control_vtable;
    AUDIO_AT(control,uint32_t,8)=AUDIO_AT(control,uint32_t,12)=1;
    void *event_control=AUDIO_AT(owner,void *,0x8220);
    if(event_control)__atomic_add_fetch(&AUDIO_AT(event_control,uint32_t,8),1,__ATOMIC_RELAXED);
    AUDIO_AT(description,void *,0x4f8)=AUDIO_AT(owner,void *,0x8218);
    AUDIO_AT(description,void *,0x500)=event_control;
    /* The native constructor moves temporary strings/shared refs and retains physics.
     * That retained physics reference is destroyed with the request data. */
    api->construct((unsigned char *)control+16,description);
    out->data=(unsigned char *)control+16;out->control=control;error=0;
done:
    api->destroy_string(description+0x10);
    api->destroy_string(description+0x548);
    return error;
}
