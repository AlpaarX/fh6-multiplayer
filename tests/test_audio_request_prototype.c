#include "audio/audio_request_prototype.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIELD(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
static _Alignas(16) unsigned char owner[0x9400],before[sizeof(owner)],info[0x6e0],physics[16];
static void *vehicle_vt[1],*physics_vt[4],*control_vt[3];
static unsigned physics_refs=1,allocations,frees,destroys,string_allocations,string_frees,assigns;
static unsigned fail_assign;
static int fail_alloc;
static AudioRequestOptions options;

static void SPAWN_ABI string_destroy(void *string)
{
    if(FIELD(string,uint64_t,24)>15) { free(FIELD(string,void *,0));++string_frees; }
    memset(string,0,32);FIELD(string,uint64_t,24)=15;
}
static void *SPAWN_ABI string_assign(void *out,const char *text,uint64_t bytes)
{
    if(++assigns==fail_assign)return NULL;
    assert(FIELD(out,uint64_t,16)==0 && FIELD(out,uint64_t,24)==15);
    if(bytes>15) {
        FIELD(out,void *,0)=malloc(bytes+1);assert(FIELD(out,void *,0));
        memcpy(FIELD(out,void *,0),text,bytes);((char *)FIELD(out,void *,0))[bytes]=0;
        FIELD(out,uint64_t,24)=bytes;++string_allocations;
    } else { memcpy(out,text,bytes);((char *)out)[bytes]=0; }
    FIELD(out,uint64_t,16)=bytes;return out;
}
static void *SPAWN_ABI allocate(uint64_t bytes)
{
    assert(bytes==AUDIO_REQUEST_ALLOCATION_BYTES);
    if(fail_alloc)return NULL;
    ++allocations;void *memory=malloc(bytes);assert(memory);memset(memory,0xcd,bytes);return memory;
}
static void SPAWN_ABI request_destroy(void *control)
{
    unsigned char *description=(unsigned char *)control+16;
    assert(FIELD(control,uint32_t,8)==0 && physics_refs==2);
    string_destroy(description+0x10);string_destroy(description+0x548);
    --physics_refs;++destroys;
}
static void SPAWN_ABI control_delete(void *control)
{ assert(FIELD(control,uint32_t,8)==0 && FIELD(control,uint32_t,12)==0);++frees;free(control); }
static void *SPAWN_ABI construct(void *out,void *input)
{
    unsigned char *d=input;
    assert(FIELD(d,uint64_t,0)==options.audio_id && FIELD(d,uint32_t,0x30)==342);
    assert(!memcmp(d+8,info+0x304,8) && FIELD(d,void *,0x38)==physics);
    assert(!memcmp(d+0x40,info+0xc,0x194));
    assert(!memcmp(d+0x1d4,owner+0x7420,0x190));
    assert(!memcmp(d+0x364,owner+0x75b0,0x190));
    assert(!memcmp(d+0x528,options.configuration,10));
    assert(FIELD(d,uint32_t,0x534)==AUDIO_REQUEST_RENDER_STANDALONE && d[0x53f]==1);
    assert(FIELD(owner,uint32_t,0x78e8)==7 && FIELD(info,uint32_t,0x6b4)==7);
    assert(FIELD(owner,unsigned char,0x9278)==0);
    assert(FIELD(d,uint32_t,0x34)==123 && FIELD(d,uint32_t,0x538)==456);
    assert(d[0x53c]==1 && d[0x53d]==255 && d[0x53e]==1 && d[0x540]==1 && d[0x541]==0 && d[0x542]==1 && d[0x543]==0);
    for(unsigned i=0x4f4;i<0x528;i++)assert(d[i]==0);
    memcpy(out,input,AUDIO_REQUEST_DATA_BYTES);++physics_refs;
    /* Native constructor consumes both strings but copies/retains physics. */
    memset(d+0x10,0,32);FIELD(d,uint64_t,0x28)=15;
    memset(d+0x548,0,32);FIELD(d,uint64_t,0x560)=15;
    return out;
}
static void initialize(void)
{
    memset(owner,0,sizeof(owner));memset(info,0,sizeof(info));memset(physics,0,sizeof(physics));
    FIELD(owner,void *,0)=vehicle_vt;FIELD(owner,void *,0x2e0)=info;FIELD(owner,void *,0x7740)=physics;
    FIELD(physics,void *,0)=physics_vt;
    FIELD(owner,uint32_t,0x78e8)=FIELD(info,uint32_t,0x6b4)=7;
    FIELD(owner,uint32_t,0x2e8)=123;FIELD(owner,uint32_t,0x2ec)=456;
    FIELD(owner,unsigned char,0x90fc)=1;
    FIELD(info,uint32_t,0)=342;
    for(unsigned i=0;i<8;i++)info[0x304+i]=(unsigned char)(30+i);
    memcpy(info+0x310,"FER_F50_95",11);FIELD(info,uint64_t,0x320)=10;FIELD(info,uint64_t,0x328)=15;
    for(unsigned i=0;i<0x194;i++)info[0xc+i]=(unsigned char)(i*3);
    for(unsigned i=0;i<0x190;i++) { owner[0x7420+i]=(unsigned char)(i*5);owner[0x75b0+i]=(unsigned char)(i*7); }
    control_vt[0]=(void *)request_destroy;control_vt[1]=(void *)control_delete;
    options=(AudioRequestOptions){.audio_id=987,.instance_name="FH6MP_AUDIO_fixture_987",.instance_name_bytes=23,
        .configuration={1,2,3,4,5,6,7,8,9,10},.variation=-1,.high_detail=1,.engine_running=1,.motor_kind=1,.option_26d6=1};
    options.instance_name_bytes=strlen(options.instance_name);
    memcpy(before,owner,sizeof(owner));
}
int main(void)
{
    initialize();
    AudioRequestApi api={.vehicle_vtable=(uint64_t)vehicle_vt,.physics_vtable=(uint64_t)physics_vt,
        .request_control_vtable=(uint64_t)control_vt,.allocate=allocate,.assign=string_assign,
        .destroy_string=string_destroy,.construct=construct};
    AudioRequestRef reference={0};
    FIELD(owner,uint32_t,0x78e8)=0;
    assert(audio_request_prepare(owner,&api,&options,&reference)==2 && !allocations && !assigns);
    FIELD(owner,uint32_t,0x78e8)=7;
    FIELD(owner,uint64_t,0x8208)=1;
    assert(audio_request_prepare(owner,&api,&options,&reference)==6 && !allocations && !assigns);
    FIELD(owner,uint64_t,0x8208)=0;
    options.audio_id=0;assert(audio_request_prepare(owner,&api,&options,&reference)==5);options.audio_id=987;
    assert(!memcmp(owner,before,sizeof(owner)));
    puts("AUDIO_PROTOTYPE_LOCAL_ROLE_PENDING_REQUEST_AND_ID_REFUSAL=PASS");

    /* Heap-backed model exercises both consumed strings on the failure path. */
    char long_model[]="FER_F50_LONG_MODEL_95";
    FIELD(info,char *,0x310)=long_model;FIELD(info,uint64_t,0x320)=strlen(long_model);FIELD(info,uint64_t,0x328)=strlen(long_model);
    fail_assign=assigns+2;
    assert(audio_request_prepare(owner,&api,&options,&reference)==7 && !reference.control && !allocations);
    assert(string_allocations==string_frees && physics_refs==1);fail_assign=0;
    fail_alloc=1;assert(audio_request_prepare(owner,&api,&options,&reference)==8 && !reference.control);
    assert(string_allocations==string_frees && physics_refs==1);fail_alloc=0;
    puts("AUDIO_PROTOTYPE_STRING_AND_REQUEST_ALLOCATION_FAILURE_OWNERSHIP=PASS");

    for(unsigned i=0;i<65;i++) {
        assert(!audio_request_prepare(owner,&api,&options,&reference));
        assert(reference.data==(unsigned char *)reference.control+16 && physics_refs==2);
        assert(FIELD(reference.control,uint32_t,8)==1 && FIELD(reference.control,uint32_t,12)==1);
        assert(!memcmp(owner,before,sizeof(owner)));
        audio_request_release(&reference);audio_request_release(&reference);
        assert(!reference.data && !reference.control && physics_refs==1);
        assert(allocations==frees && string_allocations==string_frees);
    }
    assert(destroys==65);
    puts("AUDIO_PROTOTYPE_65_PREPARE_RELEASE_SOURCE_ROLE_AND_ENGINE_FLAG_UNCHANGED=PASS");

    assert(!audio_request_prepare(owner,&api,&options,&reference));
    void *weak=reference.control;__atomic_add_fetch(&FIELD(weak,uint32_t,12),1,__ATOMIC_RELAXED);
    audio_request_release(&reference);
    /* Models the verified native worker's expired-weak-reference branch.
     * This is not a live callback-thread or audio-backend validation. */
    assert(FIELD(weak,uint32_t,8)==0 && FIELD(weak,uint32_t,12)==1 && physics_refs==1);
    assert(allocations==frees+1);
    assert(__atomic_sub_fetch(&FIELD(weak,uint32_t,12),1,__ATOMIC_ACQ_REL)==0);control_delete(weak);
    assert(allocations==frees && string_allocations==string_frees && !memcmp(owner,before,sizeof(owner)));
    puts("AUDIO_PROTOTYPE_EXPIRED_WEAK_REQUEST_DATA_RELEASED_BEFORE_CONTROL=PASS");
    return 0;
}
