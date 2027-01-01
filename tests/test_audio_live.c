#define main callback_fixture_main_unused
#define entry callback_fixture_entry_unused
#include "test_audio_callback_adapter.c"
#undef main
#undef entry
#include "audio/audio_live.h"
#include "build/audio_live_hook.h"
#include "native_audio_role_gate_fixture.h"
#include "native_audio_quality_gate_fixture.h"
typedef unsigned (SPAWN_ABI *AudioRoleGate)(const void *,unsigned char);
static AudioRoleGate role_gate;
static void *role_gate_mapping;
static unsigned requested_audio_profile;
static unsigned role_eligible(unsigned profile,unsigned granular,unsigned enabled)
{
    _Alignas(16) unsigned char frame[0x260]={0};
    AT(frame,uint32_t,0x248)=profile;AT(frame,unsigned char,0x250)=granular;
    return role_gate(frame,enabled);
}
static void install_role_gate(void)
{
    unsigned char code[1024];memset(code,0xcc,sizeof(code));
    const unsigned char prefix[]={0x55,0x41,0x54,0x48,0x89,0xcd}; /* preserve rbp/r12, rbp=rcx */
    const unsigned char yes[]={0xb8,1,0,0,0,0x41,0x5c,0x5d,0xc3};
    const unsigned char no[]={0x31,0xc0,0x41,0x5c,0x5d,0xc3};
    memcpy(code,prefix,sizeof(prefix));memcpy(code+sizeof(prefix),native_audio_role_gate_bytes,sizeof(native_audio_role_gate_bytes));
    memcpy(code+sizeof(prefix)+sizeof(native_audio_role_gate_bytes),yes,sizeof(yes));
    memcpy(code+sizeof(prefix)+AUDIO_ROLE_GATE_FALSE_OFFSET,no,sizeof(no));
    role_gate=(AudioRoleGate)map_fixture(code,sizeof(code),&role_gate_mapping);
    for(unsigned profile=0;profile<10;profile++)for(unsigned granular=0;granular<2;granular++)for(unsigned enabled=0;enabled<2;enabled++) {
        unsigned expected=enabled && (profile==0 || (granular && (profile==1 || profile==4 || profile==5)));
        assert(role_eligible(profile,granular,enabled)==expected);
    }
    assert(!role_eligible(7,1,1) && role_eligible(AUDIO_REQUEST_RENDER_REMOTE,1,1) && role_eligible(AUDIO_REQUEST_RENDER_STANDALONE,1,1));
    puts("AUDIO_LIVE_CAPTURED_NATIVE_GATE_40_CASES_REMOTE_PROFILE_ACCEPTED_NODRIVER_REJECTED=PASS");
}
typedef unsigned (SPAWN_ABI *AudioQualityGate)(const void *);
static AudioQualityGate quality_gate;
static void *quality_gate_mapping;
static void install_quality_gate(void)
{
    unsigned char *code=malloc(6000);assert(code);memset(code,0xcc,6000);
    const unsigned char prefix[]={0x41,0x55,0x45,0x33,0xed,0x48,0x89,0xca};
    const unsigned char yes[]={0xb8,1,0,0,0,0x41,0x5d,0xc3};
    const unsigned char no[]={0x31,0xc0,0x41,0x5d,0xc3};
    memcpy(code,prefix,sizeof(prefix));memcpy(code+sizeof(prefix),native_audio_quality_gate_bytes,sizeof(native_audio_quality_gate_bytes));
    memcpy(code+sizeof(prefix)+sizeof(native_audio_quality_gate_bytes),yes,sizeof(yes));
    memcpy(code+sizeof(prefix)+AUDIO_QUALITY_GATE_FALSE_OFFSET,no,sizeof(no));
    quality_gate=(AudioQualityGate)map_fixture(code,6000,&quality_gate_mapping);free(code);
    _Alignas(16) unsigned char frame[0x350]={0};
    for(unsigned quality=0;quality<2;quality++)for(unsigned muted=0;muted<2;muted++) {
        frame[0x251]=(unsigned char)quality;frame[0x26b]=(unsigned char)muted;
        assert(quality_gate(frame)==(quality && !muted));
    }
    puts("AUDIO_LIVE_CAPTURED_NATIVE_QUALITY_GATE_ZERO_POLICY_STOPS_ENGINE=PASS");
}
static _Alignas(16) unsigned char live_physics[0x7000],context[0x340],hub[0x240],settings_data[0x2700];
static void *hub_pointer=hub,*manager_token,*environment_table[9];
static unsigned database_token,world_token,environment_token,physics_refs=1,request_frees,request_destroys,parameter_updates,flags;
static void *request_table[2];
static uint64_t audio_counter=100;
static AudioRequestRef pending;
static AudioCallbackHolder queued;
static unsigned wheel_angles,wheel_speeds,wheel_steers;
static unsigned parameter_interface_updates,expected_on=1,expected_wheel_quality=100;
static float observed_wheel_phase[4],observed_wheel_speed[4];
static uint64_t fixture_now(void) { unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));return ((uint64_t)hi<<32)|lo; }
static void *expected_telemetry,*expected_interface;
static void SPAWN_ABI live_string_destroy(void *string)
{ if(AT(string,uint64_t,24)>15)free(AT(string,void *,0));memset(string,0,32);AT(string,uint64_t,24)=15; }
static void *SPAWN_ABI live_string_assign(void *out,const char *text,uint64_t bytes)
{
    if(bytes>15) { AT(out,void *,0)=malloc(bytes+1);assert(AT(out,void *,0));memcpy(AT(out,void *,0),text,bytes);((char *)AT(out,void *,0))[bytes]=0;AT(out,uint64_t,24)=bytes; }
    else { memcpy(out,text,bytes);((char *)out)[bytes]=0;AT(out,uint64_t,24)=15; }
    AT(out,uint64_t,16)=bytes;return out;
}
static void *SPAWN_ABI request_allocate(uint64_t bytes)
{ assert(bytes==0x578);void *p=malloc(bytes);assert(p);return p; }
static void *SPAWN_ABI request_construct(void *out,void *in)
{
    assert(AT(in,uint32_t,0x30)==342 && AT(in,uint32_t,0x534)==AUDIO_REQUEST_RENDER_STANDALONE && AT(in,unsigned char,0x53f)==1);
    assert(AT(car,uint32_t,0x78e8)==7 && AT(info,uint32_t,0x6b4)==7);
    requested_audio_profile=AT(in,uint32_t,0x534);
    assert(AT(in,void *,0x38)==live_physics);
    assert(AT(in,void *,0x4f8)==AT(car,void *,0x8218));
    assert(AT(AT(in,void *,0x500),uint32_t,8)==2);
    memcpy(out,in,0x568);++physics_refs;
    memset((char *)in+0x4f8,0,16);
    memset((char *)in+0x10,0,32);AT(in,uint64_t,0x28)=15;
    memset((char *)in+0x548,0,32);AT(in,uint64_t,0x560)=15;return out;
}
static void SPAWN_ABI request_destroy(void *control)
{
    assert(AT(control,uint32_t,8)==0 && physics_refs==2);
    live_string_destroy((char *)control+16+0x10);live_string_destroy((char *)control+16+0x548);
    AudioRequestRef event={AT(control,void *,16+0x4f8),AT(control,void *,16+0x500)};
    audio_request_release(&event);
    --physics_refs;++request_destroys;
}
static void SPAWN_ABI request_delete(void *control)
{ assert(!AT(control,uint32_t,8) && !AT(control,uint32_t,12));++request_frees;free(control); }
static void *SPAWN_ABI factory(AudioRequestRef *out) { *out=make_reference();return out; }
static void SPAWN_ABI submit(void *database,AudioRequestRef *factory_ref,AudioRequestRef *request,AudioCallbackHolder *callback)
{
    assert(database==hub+0x160 && *(void **)database==&database_token && !queued.active);
    assert(AT(request->control,uint32_t,8)==2 && physics_refs==2);
    pending=*request;__atomic_add_fetch(&AT(pending.control,uint32_t,12),1,__ATOMIC_RELAXED);
    assert(native_move(&queued,callback)==&queued && !callback->active);
    AudioRequestRef temporary=*factory_ref;audio_request_release(&temporary);
    temporary=*request;audio_request_release(&temporary);
}
static void *SPAWN_ABI configuration(void *manager,void *out,unsigned char local,unsigned char traffic)
{ assert(manager==&manager_token && local==1 && !traffic);memset(out,0,10);return out; }
static void *SPAWN_ABI get_settings(void) { return settings_data; }
static void *SPAWN_ABI environment(void *world_context,unsigned char value)
{ assert(world_context==context && !value);return &environment_table; }
static void *SPAWN_ABI get_environment(void *object)
{ assert(object==&environment_table);return &environment_token; }
static void *SPAWN_ABI lookup(void *world_context,void **owner)
{ assert(world_context==context && *owner==car);return NULL; }
static unsigned SPAWN_ABI motor(void *physical) { assert(physical==live_physics);return 0; }
static void SPAWN_ABI rpm(void *physical,float value)
{ assert(physical==live_physics && value>=0 && value<=3142);AT(physical,float,0x1b0)=value; }
static unsigned SPAWN_ABI wheel_count(void *p) { assert(p==live_physics);return 4; }
static void SPAWN_ABI wheel_steering(void *p,float v) { assert(p==live_physics && v==.25f);++wheel_steers; }
static void SPAWN_ABI wheel_angle(void *p,unsigned char i,float v) { assert(p==live_physics && i<4 && v>=-4.2f && v<=4.2f);observed_wheel_phase[i]=v;++wheel_angles; }
static void SPAWN_ABI wheel_speed(void *p,unsigned char i,float v) { assert(p==live_physics && i<4 && (v==10 || v==0));observed_wheel_speed[i]=v;++wheel_speeds; }
static void SPAWN_ABI parameters(void *telemetry,void *physical,unsigned char on,unsigned char found,void *env,float dt)
{ assert(telemetry==expected_telemetry && physical==live_physics && on==expected_on && !found && env==&environment_token && dt>0 && dt<=.25f);++parameter_updates; }
static void *SPAWN_ABI detailed_state(void *out,void *physical,void *entity,void *smoothing,
    const void *contact,void *world_data,float shutdown_rpm,unsigned char on,unsigned char special)
{
    assert(physical==live_physics && !entity && smoothing==car+0x8260 && !*(const uint64_t *)contact);
    assert(world_data==&world_token && shutdown_rpm==713.0f && on==expected_on && special==3);
    memset(out,0,0x350);AT(out,float,0xa0)=AT(physical,float,0x1b0);
    AT(out,unsigned char,0x26a)=on;AT(out,unsigned char,0x34f)=0xa5;
    assert(!quality_gate(out) && AT(out,float,0x280)==0);return out;
}
static void SPAWN_ABI interface_detailed(void *object,float dt,const void *frame)
{
    assert(object==expected_interface && dt>0 && dt<=.25f && frame);
    assert(AT(frame,float,0xa0)==AT(live_physics,float,0x1b0));
    assert(quality_gate(frame)==expected_on && AT(frame,unsigned char,0x251)==100 &&
           AT(frame,unsigned char,0x252)==expected_wheel_quality && AT(frame,float,0x280)==.875f);
    assert(AT(frame,unsigned char,0x26a)==expected_on && AT(frame,unsigned char,0x34f)==0xa5);
    ++parameter_interface_updates;
}
static float SPAWN_ABI interface_gain(void *object)
{ assert(object==expected_interface);return .875f; }
static void SPAWN_ABI interface_fallback(void *object,float dt,const void *frame)
{ (void)object;(void)dt;(void)frame;assert(!"Detailed engine update must use slot 0x18, not fallback slot 0x20"); }
static void SPAWN_ABI add_flags(void *object,uint32_t bits)
{ assert(object==expected_interface && parameter_interface_updates==parameter_updates);flags|=bits; }
static void SPAWN_ABI remove_flags(void *object,uint32_t bits) { assert(object==expected_interface);flags&=~bits; }
static void complete(void)
{
    assert(thread_id()!=engine_thread && queued.active && pending.control);
    uint32_t strong=__atomic_load_n(&AT(pending.control,uint32_t,8),__ATOMIC_ACQUIRE);
    while(strong && !__atomic_compare_exchange_n(&AT(pending.control,uint32_t,8),&strong,strong+1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) { }
    if(strong) {
        AudioRequestRef refs[3];AudioNativeCompletion result;start_refs(refs,&result);
        expected_interface=refs[1].data;expected_telemetry=refs[2].data;
        /* Reproduce the real native factory gate. Copying car role 7 into the
         * audio request reproduces the observed resource/interface-only result. */
        if(!role_eligible(requested_audio_profile,1,1)) {
            audio_request_release(&refs[2]);result.telemetry=(AudioRequestRef){0};
        }
        queued.active->table->invoke(queued.active,&result);drop_refs(refs);
        AudioRequestRef held=pending;audio_request_release(&held);
    }
    audio_callback_destroy(&queued);
    if(__atomic_sub_fetch(&AT(pending.control,uint32_t,12),1,__ATOMIC_ACQ_REL)==0)request_delete(pending.control);
    pending=(AudioRequestRef){0};
}
#ifdef _WIN32
static DWORD WINAPI complete_worker(void *unused) { (void)unused;complete();return 0; }
static void finish(void) { HANDLE t=CreateThread(NULL,0,complete_worker,NULL,0,NULL);assert(t);join(t); }
#else
static void *complete_worker(void *unused) { (void)unused;complete();return NULL; }
static void finish(void) { pthread_t t;assert(!pthread_create(&t,NULL,complete_worker,NULL));join(t); }
#endif
static void live_world(AudioLiveState *state)
{
    world();memset(live_physics,0,sizeof(live_physics));AT(live_physics,void *,0)=physics_table;
    AT(car,void *,0x7740)=live_physics;AT(car,void *,0x2f8)=context;
    AT(context,void *,0x58)=&world_token;
    AT(car,float,0x927c)=713.0f;AT(car,unsigned char,0xd8c)=3;
    AT(context,void *,0x338)=&manager_token;AT(hub,void *,0x160)=&database_token;
    physics_table[0x1378/8]=(uint64_t)motor;physics_table[0x668/8]=(uint64_t)rpm;
    physics_table[0x208/8]=(uint64_t)wheel_count;physics_table[0x1358/8]=(uint64_t)wheel_steering;
    physics_table[0x928/8]=(uint64_t)wheel_angle;physics_table[0x950/8]=(uint64_t)wheel_speed;
    object_table[0x48/8]=(uint64_t)interface_gain;object_table[0x18/8]=(uint64_t)interface_detailed;object_table[0x20/8]=(uint64_t)interface_fallback;object_table[0x58/8]=(uint64_t)add_flags;object_table[0x60/8]=(uint64_t)remove_flags;
    environment_table[0]=(void *)environment_table;environment_table[0x40/8]=(void *)get_environment;
    request_table[0]=(void *)request_destroy;request_table[1]=(void *)request_delete;
    memcpy(info+0x310,"FER_F50_95",11);AT(info,uint64_t,0x320)=10;AT(info,uint64_t,0x328)=15;
    const unsigned base_fields[2]={0x8218,0x8248};
    for(unsigned i=0;i<2;i++) {
        AudioRequestRef base=make_reference();
        AT(car,void *,base_fields[i])=base.data;AT(car,void *,base_fields[i]+8)=base.control;
    }
    command.clock_frequency=UINT64_C(3000000000);
    *state=(AudioLiveState){.enabled=1,.api={
        .request={.vehicle_vtable=(uint64_t)vehicle_table,.physics_vtable=(uint64_t)physics_table,
            .request_control_vtable=(uint64_t)request_table,.allocate=request_allocate,.assign=live_string_assign,
            .event_control_vtable=(uint64_t)control_table,.resource_control_vtable=(uint64_t)control_table,
            .destroy_string=live_string_destroy,.construct=request_construct},
        .attachment={.audio_interface_vtable=(uint64_t)object_table,.attach=attach},.free_functor=free_functor,
        .factory=factory,.submit=submit,.configuration=configuration,.environment=environment,.lookup=lookup,
        .settings=get_settings,.parameters=parameters,.detailed_state=detailed_state,.database_global=(uint64_t)&hub_pointer,
        .counter=(uint64_t)&audio_counter,.type_info_vtable=(uint64_t)type_info_table,.sweep=1}};
    memcpy(original,car,sizeof(car));
}
int main(void)
{
    engine_thread=thread_id();control_table[0]=(void *)destroy_data;control_table[1]=(void *)delete_control;install_native_fixture();install_role_gate();install_quality_gate();
    size_t bytes=(sizeof(audio_live_hook_bytes)+16+4095)&~(size_t)4095;void *mapping;
#ifdef _WIN32
    mapping=VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(mapping);
#else
    mapping=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(mapping!=MAP_FAILED);
#endif
    memset(mapping,0,16);memcpy((char *)mapping+16,audio_live_hook_bytes,sizeof(audio_live_hook_bytes));
#ifdef _WIN32
    DWORD old;assert(VirtualProtect(mapping,bytes,PAGE_EXECUTE_READ,&old));assert(FlushInstructionCache(GetCurrentProcess(),mapping,bytes));
#else
    assert(!mprotect(mapping,bytes,PROT_READ|PROT_EXEC));
#endif
    void (SPAWN_ABI *tick)(SpawnCommand *,AudioLiveState *,float)=(void *)((char *)mapping+16+SPAWN_AUDIO_TICK);
#ifdef AUDIO_LIVE_SOURCE_FIXTURE
    tick=spawn_audio_tick;
#endif
    AudioLiveState state;live_world(&state);
    assert(!audio_live_unstarted_after_stop(&state,0));
    state.stop=1;assert(audio_live_unstarted_after_stop(&state,0));
    assert(!audio_live_unstarted_after_stop(&state,1));
    state.callback.bridge.callback_leases=1;assert(!audio_live_unstarted_after_stop(&state,0));
    state.callback.bridge.callback_leases=0;
    tick(&command,&state,.016f);
    assert(state.safe_to_unhook && state.status==AUDIO_LIVE_STOPPED && !state.callback.table.copy);
    release_car_audio();assert(allocations==frees);
    puts("AUDIO_LIVE_UNSTARTED_STOP_REQUIRES_PUBLISHED_STOP_NO_CALLBACK_NO_REFERENCES=PASS");
    live_world(&state);tick(&command,&state,.016f);
    assert(!audio_live_unstarted_after_stop(&state,0));
    assert(state.status==AUDIO_LIVE_LOADING && !state.error && !state.safe_to_unhook && physics_refs==2);
    finish();assert(!memcmp(car,original,sizeof(car)) && !attached);
    tick(&command,&state,.016f);
    assert(state.status==AUDIO_LIVE_ATTACHED && !state.error && state.updates==1 && attached==1 && physics_refs==1);
    assert(parameter_updates==1 && parameter_interface_updates==1 && (flags&4) && state.audio_id==101 && AT(car,uint64_t,0x8200)==101);
    assert(state.instance_ref.data==expected_interface && state.telemetry.data==expected_telemetry);
    assert(!AT(car,void *,0x8228) && !AT(car,void *,0x8230) && !AT(car,void *,0x8238) && !AT(car,void *,0x8240));
    unsigned before=parameter_updates;
    /* Reproduce the native car-side condition before another controller tick. */
    if(AT(car,void *,0x8228))parameters(AT(car,void *,0x8228),live_physics,0,0,&environment_token,.016f);
    tick(&command,&state,.016f);
    assert(parameter_updates==before+1 && state.updates==2);
    assert(AT(car,uint32_t,0x78e8)==7 && AT(info,uint32_t,0x6b4)==7 && AT(car,unsigned char,0x9278)==0);
    state.api.sweep=0;expected_wheel_quality=0;
    command.playback_engine=(EngineFrame){.rpm=4500,.running=1,.at=fixture_now()};
    tick(&command,&state,.016f);
    assert(AT(live_physics,float,0x1b0)>471.23f && AT(live_physics,float,0x1b0)<471.25f);
    expected_wheel_quality=100;command.playback_engine.wheels=1;command.playback_engine.steering=.25f;
    for(unsigned i=0;i<4;i++) { command.playback_engine.phase[i]=1;command.playback_engine.speed[i]=10; }
    command.playback_engine.at=fixture_now();tick(&command,&state,.016f);
    assert(wheel_angles==4 && wheel_speeds==4 && wheel_steers==1);
    expected_wheel_quality=0;command.playback_engine.phase[0]=NAN;tick(&command,&state,.016f);
    for(unsigned i=0;i<4;i++)assert(observed_wheel_speed[i]==0);
    command.playback_engine.phase[0]=1;command.playback_engine.at=fixture_now();
    /* Frozen angles + fresh packets + stale nonzero rates must stop within250ms. */
    state.wheel_progress=fixture_now()-command.clock_frequency/2;
    tick(&command,&state,.016f);assert(!state.wheel_audio_active);
    float held[4];memcpy(held,observed_wheel_phase,sizeof(held));
    for(unsigned repeat=0;repeat<600;repeat++) {
        command.playback_engine.at=fixture_now();tick(&command,&state,.016f);
        for(unsigned i=0;i<4;i++)assert(observed_wheel_speed[i]==0 && observed_wheel_phase[i]==held[i]);
    }
    /* Road-speed whole-turn alias: position progress still proves movement. */
    expected_wheel_quality=100;command.playback_frame.count=1;command.playback_frame.position[0][0]=1;
    tick(&command,&state,.016f);assert(state.wheel_audio_active);
    command.playback_frame.count=0;
    /* New phase progression restarts rolling, including a stationary burnout. */
    expected_wheel_quality=100;command.playback_engine.phase[0]=1.1f;
    command.playback_engine.at=fixture_now();tick(&command,&state,.016f);assert(state.wheel_audio_active);
    expected_wheel_quality=0;
    for(unsigned i=0;i<4;i++)command.playback_engine.speed[i]=0;
    tick(&command,&state,.016f);assert(!state.wheel_audio_active);
    for(unsigned i=0;i<4;i++)assert(observed_wheel_speed[i]==0);
    /* Start, then expire the input: the previous velocity must be cleared. */
    expected_wheel_quality=100;
    for(unsigned i=0;i<4;i++)command.playback_engine.speed[i]=10;
    command.playback_engine.phase[0]=1.2f;command.playback_engine.at=fixture_now();tick(&command,&state,.016f);
    expected_on=0;expected_wheel_quality=0;command.playback_engine.at=fixture_now()-command.clock_frequency;
    tick(&command,&state,.016f);for(unsigned i=0;i<4;i++)assert(observed_wheel_speed[i]==0);
    puts("AUDIO_LIVE_WHEEL_STOP_FROZEN_FRESH_PACKETS_STALE_INPUT_AND_RESTART=PASS");
    command.playback_engine.wheels=0;
    puts("AUDIO_LIVE_PEER_NATIVE_WHEEL_PHASE_SPEED_STEERING_AND_INVALID_REFUSAL=PASS");
    expected_on=1;command.playback_engine.rpm=1500;command.playback_engine.at=fixture_now();
    tick(&command,&state,.016f);
    assert(state.peer_rpm==1500); /* Fresh input restarts directly after stale mute. */
    expected_on=0;command.playback_engine.running=0;tick(&command,&state,.016f);
    assert(AT(live_physics,float,0x1b0)==0);
    command.playback_engine.running=1;command.playback_engine.at=0;
    tick(&command,&state,.016f);assert(AT(live_physics,float,0x1b0)==0);
    command.playback_engine.at=fixture_now()-command.clock_frequency;
    tick(&command,&state,.016f);assert(AT(live_physics,float,0x1b0)==0);
    command.playback_engine.at=fixture_now()+command.clock_frequency;
    tick(&command,&state,.016f);assert(AT(live_physics,float,0x1b0)==0);
    command.playback_engine.at=fixture_now();command.playback_engine.rpm=NAN;
    tick(&command,&state,.016f);assert(AT(live_physics,float,0x1b0)==0);
    expected_on=1;command.playback_engine=(EngineFrame){.rpm=2500,.running=1,.at=fixture_now()};
    tick(&command,&state,.016f);assert(state.peer_rpm==2500);
    puts("AUDIO_LIVE_PEER_RPM_SMOOTH_ENGINE_OFF_STALE_INVALID_AND_RECOVERY=PASS");
    command.cancel=1;command.state=SP_REMOVED;command.car=NULL;tick(&command,&state,.016f);
    assert(state.safe_to_unhook && state.status==AUDIO_LIVE_STOPPED && !state.instance_ref.data && !state.telemetry.data);release_car_audio();assert(allocations==frees && request_frees==1 && request_destroys==1);
    puts("AUDIO_LIVE_RELOCATED_SUBMIT_ATTACH_PRIVATE_REFERENCES_SINGLE_WRITER_DETAILED_FRAME_AND_REMOVAL=PASS");
    expected_wheel_quality=100;live_world(&state);tick(&command,&state,.016f);assert(state.status==AUDIO_LIVE_LOADING);
    command.cancel=1;command.state=SP_REMOVED;command.car=NULL;tick(&command,&state,.016f);
    assert(!state.safe_to_unhook && state.status==AUDIO_LIVE_STOPPING && physics_refs==1);
    release_car_audio();memcpy(original,car,sizeof(car));
    finish();tick(&command,&state,.016f);
    assert(state.safe_to_unhook && state.status==AUDIO_LIVE_STOPPED && request_frees==2 && request_destroys==2 && allocations==frees);
    assert(!memcmp(car,original,sizeof(car)));
    puts("AUDIO_LIVE_PENDING_CANCEL_WEAK_COMPLETION_AND_UNHOOK_LEASE=PASS");
#ifdef _WIN32
    assert(VirtualFree(mapping,0,MEM_RELEASE));assert(VirtualFree(native_fixture_memory,0,MEM_RELEASE));
    assert(VirtualFree(role_gate_mapping,0,MEM_RELEASE));assert(VirtualFree(quality_gate_mapping,0,MEM_RELEASE));
#else
    assert(!munmap(mapping,bytes));assert(!munmap(native_fixture_memory,4096));
    assert(!munmap(role_gate_mapping,4096));assert(!munmap(quality_gate_mapping,8192));
#endif
    return 0;
}
#ifdef _WIN32
void entry(void) { ExitProcess((UINT)main()); }
#endif
