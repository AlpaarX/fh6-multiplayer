#include "audio/audio_live.h"
#include "audio/presentation_sweep.h"
#include "world/world_native.h"
#define AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
#ifdef AUDIO_MODULE_CONTROL
__attribute__((section(".audio_control"))) AudioLiveState spawn_audio_control;
__attribute__((section(".world_control"))) WorldNativeState spawn_world_control;
#endif
static uint64_t now(void)
{ unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));return ((uint64_t)hi<<32)|lo; }
static void stop_audio(AudioLiveState *s)
{
    s->status=AUDIO_LIVE_STOPPING;
    if(s->callback.table.copy)audio_bridge_cancel(&s->callback.bridge);
    audio_request_release(&s->request);
    audio_request_release(&s->instance_ref);
    audio_request_release(&s->telemetry);
    if(s->callback.table.copy)audio_bridge_cancel(&s->callback.bridge);
    if(!s->callback.table.copy || audio_bridge_quiescent(&s->callback.bridge)) {
        s->status=AUDIO_LIVE_STOPPED;__atomic_store_n(&s->safe_to_unhook,1,__ATOMIC_RELEASE);
    }
}
static int start_audio(SpawnCommand *c,AudioLiveState *s)
{
    AudioLiveApi *a=&s->api;
    if(!a->factory || !a->submit || !a->configuration || !a->settings || !a->environment ||
       !a->lookup || !a->parameters || !a->detailed_state || !a->counter || !a->database_global ||
       !a->type_info_vtable || !c->clock_frequency || !c->new_generation)return 30;
    if(!audio_callback_initialize(&s->callback,c->new_generation,(void *)a->type_info_vtable,a->free_functor))return 31;
    void *context=AT(c->car,void *,0x2f8),*manager=context ? AT(context,void *,0x338):0;
    void *hub=AT(a->database_global,void *,0),*settings=a->settings();
    if(!manager || !hub || !AT(hub,void *,0x160) || !settings)return 32;
    AudioRequestOptions options={0};
    options.audio_id=__atomic_add_fetch((uint64_t *)a->counter,1,__ATOMIC_RELAXED);
    if(!options.audio_id)return 33;
    char name[40];const char prefix[]="FH6MP_AUDIO_";unsigned n=0;
    for(;n<sizeof(prefix)-1;n++)name[n]=prefix[n];
    for(unsigned i=0;i<16;i++) { unsigned digit=(unsigned)(options.audio_id>>((15-i)*4))&15;name[n++]=(char)(digit<10 ? '0'+digit:'a'+digit-10); }
    name[n]=0;options.instance_name=name;options.instance_name_bytes=n;
    a->configuration(manager,options.configuration,1,0);
    options.high_detail=options.engine_running=1;
    void *physics=AT(c->car,void *,0x7740),*table=AT(physics,void *,0);
    typedef unsigned (SPAWN_ABI *Motor)(void *);
    options.motor_kind=((Motor)AT(table,void *,0x1378))(physics)==6;
    options.special_car=AT(c->car,unsigned char,0x9268);
    options.option_26d6=AT(settings,unsigned char,0x26d6);options.option_230=AT(hub,unsigned char,0x230);
    int error=audio_request_prepare(c->car,&a->request,&options,&s->request);
    if(error)return 40+error;
    AudioCallbackHolder callback={0};AudioRequestRef factory={0},transfer=s->request;
    if(!audio_callback_make(&s->callback,&callback))return 34;
    a->factory(&factory);
    if(!factory.data || !factory.control) { audio_request_release(&factory);audio_callback_destroy(&callback);return 35; }
    /* Native submit consumes factory, request temporary, callback. Our retained
     * request cancels both weak-gated completion stages independently of car life. */
    __atomic_add_fetch(&AT(transfer.control,uint32_t,8),1,__ATOMIC_RELAXED);
    a->submit((unsigned char *)hub+0x160,&factory,&transfer,&callback);
    s->audio_id=options.audio_id;s->owner=(uint64_t)c->car;s->started=now();s->status=AUDIO_LIVE_LOADING;return 0;
}
/* Fresh packets may repeat a frozen/paused source physics snapshot. Angles
 * must actually progress before a nonzero velocity can remain authoritative. */
static unsigned char peer_wheels(SpawnCommand *c,AudioLiveState *s,void *physics)
{
    const EngineFrame *f=&c->playback_engine;void *vt=AT(physics,void *,0);
    typedef unsigned (SPAWN_ABI *Count)(void *);
    typedef void (SPAWN_ABI *Scalar)(void *,float);
    typedef void (SPAWN_ABI *Wheel)(void *,unsigned char,float);
    s->wheel_audio_active=0;
    uint64_t stamp=now();
    int valid=engine_frame_fresh(f,stamp,c->clock_frequency) && f->wheels &&
        f->steering>=-1.6f && f->steering<=1.6f;
    for(unsigned i=0;i<4;i++)valid=valid && f->phase[i]>=-3.142f && f->phase[i]<=3.142f && f->speed[i]>=-2000 && f->speed[i]<=2000;
    if(!valid && !s->wheel_initialized)return 0;
    if(((Count)AT(vt,void *,0x208))(physics)!=4)return 0;
    int rotating=0,progress=!s->wheel_initialized;
    if(valid) {
        for(unsigned i=0;i<4;i++) {
            float d=f->phase[i]-s->wheel_source_phase[i];
            if(d>.002f || d<-.002f)progress=1;
            if(f->speed[i]>.05f || f->speed[i]<-.05f)rotating=1;
        }
        /* Exact whole turns between packets can repeat angles at road speed.
         * Authoritative pose progress prevents that sampling alias from looking
         * like a paused source. It does not suppress stationary burnouts. */
        if(c->playback_frame.count && c->playback_frame.count<=3) {
            const float *position=c->playback_frame.position[c->playback_frame.count-1];
            for(unsigned i=0;i<3;i++) {
                float d=position[i]-s->wheel_source_position[i];
                if(d>.02f || d<-.02f)progress=1;
                s->wheel_source_position[i]=position[i];
            }
        }
        if(progress)s->wheel_progress=stamp;
        for(unsigned i=0;i<4;i++)s->wheel_source_phase[i]=f->phase[i];
        s->wheel_initialized=1;
        ((Scalar)AT(vt,void *,0x1358))(physics,f->steering);
        s->wheel_audio_active=rotating && stamp>=s->wheel_progress && stamp-s->wheel_progress<=c->clock_frequency/4;
    }
    float age=valid ? (float)(stamp-f->at)/(float)c->clock_frequency:0;if(age>.1f)age=.1f;
    for(unsigned i=0;i<4;i++) {
        if(s->wheel_audio_active)s->wheel_hold_phase[i]=f->phase[i]+f->speed[i]*age;
        else if(valid && !rotating)s->wheel_hold_phase[i]=f->phase[i];
        ((Wheel)AT(vt,void *,0x928))(physics,i,s->wheel_hold_phase[i]);
        /* Do not leave the last native angular velocity alive after input loss. */
        ((Wheel)AT(vt,void *,0x950))(physics,i,s->wheel_audio_active ? f->speed[i]:0);
    }
    return (unsigned char)s->wheel_audio_active;
}
#ifdef AUDIO_MODULE_CONTROL
extern void SPAWN_ABI spawn_join_tick(SpawnCommand *);
#endif
void SPAWN_ABI spawn_audio_tick(SpawnCommand *c,AudioLiveState *s,float dt)
{
#ifdef AUDIO_MODULE_CONTROL
    if(c->magic==SPAWN_MAGIC && spawn_world_control.enabled) {
        void *manager=AT(c->app,void *,0x1d0);
        int paused=!manager || AT(manager,unsigned char,0x38);
        world_native_tick(&spawn_world_control,paused,c->deadline && now()<c->deadline);
    }
    spawn_join_tick(c);
#endif
    if(!s->enabled)return;
    if(s->stop || c->cancel || (s->status && (c->state!=SP_READY || (uint64_t)c->car!=s->owner))) { stop_audio(s);return; }
    if(c->state!=SP_READY)return;
    if(!s->status && !s->api.sweep &&
       !engine_frame_fresh(&c->playback_engine,now(),c->clock_frequency))return;
    if(!s->status) {
        s->error=start_audio(c,s);
        if(s->error) { c->cancel=1;stop_audio(s);return; }
    }
    if(s->status==AUDIO_LIVE_LOADING) {
        int result=audio_callback_attach(&s->callback,c,c->thread_id,&s->api.attachment);
        if(result==AUDIO_ATTACH_REFUSED) { s->error=60;c->cancel=1;stop_audio(s);return; }
        if(result==AUDIO_ATTACH_DONE) {
            AT(c->car,uint64_t,0x8200)=s->audio_id;
            /* Native attachment establishes the concrete backend relationships.
             * Move its two shared references into this controller without changing
             * counts. Leaving them on the car lets the stock no-driver updater
             * enqueue engine-off parameters and fallback frames every tick. The
             * controller releases both before reporting safe_to_unhook. Resource
             * and event references remain owned by the retained native car. */
            s->instance_ref=(AudioRequestRef){AT(c->car,void *,0x8238),AT(c->car,void *,0x8240)};
            s->telemetry=(AudioRequestRef){AT(c->car,void *,0x8228),AT(c->car,void *,0x8230)};
            AT(c->car,void *,0x8238)=AT(c->car,void *,0x8240)=0;
            AT(c->car,void *,0x8228)=AT(c->car,void *,0x8230)=0;
            audio_request_release(&s->request);s->status=AUDIO_LIVE_ATTACHED;
        } else if(now()-s->started>c->clock_frequency*15) { s->error=61;c->cancel=1;stop_audio(s);return; }
    }
    if(s->status!=AUDIO_LIVE_ATTACHED)return;
    void *physics=AT(c->car,void *,0x7740),*instance=s->instance_ref.data,*telemetry=s->telemetry.data;
    if(!physics || AT(physics,uint64_t,0)!=c->physics_vt || !instance ||
       AT(instance,uint64_t,0)!=s->api.attachment.audio_interface_vtable || !telemetry) {
        s->error=62;c->cancel=1;stop_audio(s);return;
    }
    if(AT(c->car,void *,0x8238) || AT(c->car,void *,0x8240) ||
       AT(c->car,void *,0x8228) || AT(c->car,void *,0x8230)) {
        s->error=66;c->cancel=1;stop_audio(s);return;
    }
    if(!(dt>=0 && dt<=.25f))dt=1.0f/60;
    unsigned char engine_on=1;
    if(!s->api.sweep) {
        const EngineFrame *engine=&c->playback_engine;
        engine_on=engine_frame_fresh(engine,now(),c->clock_frequency) && engine->running;
        float target=engine_on ? engine->rpm:0;
        float alpha=dt*20;if(alpha>1)alpha=1;
        if(!s->peer_rpm_initialized || !engine_on)s->peer_rpm=target;
        else s->peer_rpm+=(target-s->peer_rpm)*alpha;
        s->peer_rpm_initialized=engine_on;
        typedef void (SPAWN_ABI *Scalar)(void *,float);
        ((Scalar)AT(AT(physics,void *,0),void *,0x668))(physics,s->peer_rpm*.10471975511966f);
    }
    unsigned char wheel_audio=s->api.sweep ? 1:peer_wheels(c,s,physics);
    if(s->api.sweep) {
        float phase,steer,rpm;presentation_sweep(now()-s->started,c->clock_frequency,&phase,&steer,&rpm);
        typedef void (SPAWN_ABI *Scalar)(void *,float);
        ((Scalar)AT(AT(physics,void *,0),void *,0x668))(physics,rpm);
    }
    void *context=AT(c->car,void *,0x2f8),*environment=s->api.environment(context,0);
    if(!environment) { s->error=63;c->cancel=1;stop_audio(s);return; }
    typedef void *(SPAWN_ABI *GetEnvironment)(void *);
    environment=((GetEnvironment)AT(AT(environment,void *,0),void *,0x40))(environment);
    if(!environment) { s->error=64;c->cancel=1;stop_audio(s);return; }
    void *owner=c->car,*entity=s->api.lookup(context,&owner);
    unsigned char found=entity!=0;
    void *world=context ? AT(context,void *,0x58):0;
    if(!world) { s->error=65;c->cancel=1;stop_audio(s);return; }
    if(!(dt>=0 && dt<=.25f))dt=1.0f/60;
    s->api.parameters(telemetry,physics,engine_on,found,environment,dt);
    /* Stock detailed update: build all 848 bytes before enabling detail bit 4.
     * The native queued interface copies the frame; no stack address escapes. */
    _Alignas(16) unsigned char frame[0x350]={0};
    uint64_t contact=0;
    s->api.detailed_state(frame,physics,entity,(unsigned char *)c->car+0x8260,
        &contact,world,AT(c->car,float,0x927c),engine_on,AT(c->car,unsigned char,0xd8c));
    void *table=AT(instance,void *,0);
    /* Stock2ad0420 enriches the builder output with the quality-policy word.
     * Engine renderer2919130 stops its event when frame251 remains zero.
     * These are numeric quality levels, not booleans: the working local car
     * submits100 and engine2919130 forwards frame251 as QualityLevel. A value1
     * passes its nonzero gate but selects the lowest event quality.
     * This standalone high-detail control uses full engine/wheel quality.
     * Stock also copies the interface's native gain into frame280. */
    frame[0x251]=100;
    /* Native wheel renderer28d40fd/28d410a stops the tire event at quality0. */
    frame[0x252]=wheel_audio ? 100:0;
    if(!engine_on)frame[0x26b]=1; /* Native event stop gate; no car runtime flag mutation. */
    typedef float (SPAWN_ABI *GetGain)(void *);
    AT(frame,float,0x280)=((GetGain)AT(table,void *,0x48))(instance);
    typedef void (SPAWN_ABI *DetailedUpdate)(void *,float,const void *);
    typedef void (SPAWN_ABI *Flags)(void *,uint32_t);
    ((DetailedUpdate)AT(table,void *,0x18))(instance,dt,frame);
    ((Flags)AT(table,void *,0x58))(instance,4 | (found ? 16:8));
    ((Flags)AT(table,void *,0x60))(instance,found ? 8:16);
    ++s->updates;
}
