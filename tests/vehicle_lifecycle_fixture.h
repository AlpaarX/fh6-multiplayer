#pragma once
/* Research-only synthetic vehicle ownership/lifecycle checks. Requires the
 * shared host adapter definitions preceding its guarded include. */
static _Alignas(16) BYTE fx_owner[0x98e0],fx_car[0x98e0],fx_info[0x6e0],fx_created_info[0x6e0],fx_task[0xe8],fx_physics[0x700];
static ULONG_PTR fx_physics_vt[0x1368/8];
static unsigned fx_placements,fx_activations,fx_actor_removals,fx_resets;
static ULONG_PTR fx_traffic_manager;
static ULONG_PTR fx_vehicle_vt[0x50],fx_task_vt[8],fx_sim_vt[0x40],fx_sim[0x100/8];
static ULONG_PTR fx_source_vector[3],fx_source_entries[1];
static unsigned fx_source_addrefs,fx_source_releases;
static ULONG_PTR fx_module_table[65],fx_module[2];
#define fx_module_vt (fx_module_table+1)
static BYTE fx_unload_task[0x30],fx_weak[16];
static ULONG_PTR fx_weak_vt[8];
static unsigned fx_unload_releases;
static BOOL fx_weak_complete;
static BOOL fx_stream_alloc;
static unsigned fx_allocs,fx_copies,fx_destroys,fx_frees,fx_factories,fx_addrefs,fx_releases,fx_request_releases,fx_removes;
static BOOL fx_bad,fx_no_alloc;
static SpawnCommand fx_expected;
static void *SPAWN_ABI fx_alloc(uint64_t size)
{ ++fx_allocs; if(size!=0x6e0 && !(fx_stream_alloc && size==0x78))fx_bad=TRUE; return fx_no_alloc ? NULL : HeapAlloc(GetProcessHeap(),0,(SIZE_T)size); }
static void *SPAWN_ABI fx_copy(void *out,const void *source)
{ ++fx_copies; if(source!=fx_info)fx_bad=TRUE; memcpy(out,source,0x6e0); return out; }
static void SPAWN_ABI fx_destroy(void *p) { (void)p; ++fx_destroys; }
static void SPAWN_ABI fx_free(void *p,uint64_t size)
{ ++fx_frees; if(size!=0x6e0 || fx_destroys!=fx_frees)fx_bad=TRUE; HeapFree(GetProcessHeap(),0,p); }
static void *SPAWN_ABI fx_factory(void *sim,void **out,void *parameters,unsigned char a,unsigned char b,const void *label)
{
    ++fx_factories;
    if(sim!=fx_sim || a!=3 || b!=1 || memcmp(label,fx_expected.label,32) ||
       memcmp((BYTE *)parameters+0x3f0,fx_expected.target,16) || !((BYTE *)parameters)[0x422])fx_bad=TRUE;
    memcpy(fx_created_info,parameters,sizeof(fx_created_info));
    ULONG_PTR created_info=(ULONG_PTR)fx_created_info;memcpy(fx_car+0x2e0,&created_info,8);
    memcpy(fx_car+0x78e8,fx_created_info+0x6b4,4);
    fx_car[0x9361]=0;
    *out=fx_task; return out;
}
static void SPAWN_ABI fx_place(void *car)
{
    if(car!=fx_car || fx_addrefs<=fx_releases)fx_bad=TRUE;
    ++fx_placements;
    memcpy(fx_physics+0x40,fx_created_info+0x3f0,16);
    memcpy(fx_car+0x9000,fx_created_info+0x3f0,16);
}
static void SPAWN_ABI fx_activate(void *car)
{
    if(car!=fx_car || fx_car[0x9361] || fx_addrefs<=fx_releases ||
       memcmp(fx_physics+0x40,fx_expected.target,16))fx_bad=TRUE;
    ++fx_activations;fx_car[0x9361]=1;
}
static unsigned fx_moves,fx_coast_calls;
static void SPAWN_ABI fx_coast(void *physics,const float *velocity)
{
    if(physics!=fx_physics+0x570 || ((ULONG_PTR)velocity&15) || velocity[0]!=1 ||
       !fx_car[0x9361] || fx_addrefs<=fx_releases)fx_bad=TRUE;
    ++fx_coast_calls;
}
static void SPAWN_ABI fx_move(void *car,const float *position,const float *basis)
{
    if(car!=fx_car || ((ULONG_PTR)position&15) || ((ULONG_PTR)basis&15) ||
       fx_addrefs<=fx_releases || !fx_car[0x9361])fx_bad=TRUE;
    ++fx_moves;memcpy(fx_physics+0x40,position,16);
}
static unsigned fx_position_calls,fx_orientation_calls;
static unsigned fx_presentation_calls;
static float fx_presentation_phase[4],fx_presentation_speed[4],fx_presentation_steer,fx_presentation_rpm;
static uint32_t SPAWN_ABI fx_wheel_count(void *physics)
{ if(physics!=fx_physics+0x570)fx_bad=TRUE;return 4; }
static void SPAWN_ABI fx_presentation_steering(void *physics,float value)
{ if(physics!=fx_physics+0x570)fx_bad=TRUE;fx_presentation_steer=value;++fx_presentation_calls; }
static void SPAWN_ABI fx_presentation_engine(void *physics,float value)
{ if(physics!=fx_physics+0x570)fx_bad=TRUE;fx_presentation_rpm=value;++fx_presentation_calls; }
static void SPAWN_ABI fx_presentation_angle(void *physics,unsigned char wheel,float value)
{ if(physics!=fx_physics+0x570 || wheel>=4) { fx_bad=TRUE;return; }fx_presentation_phase[wheel]=value;++fx_presentation_calls; }
static void SPAWN_ABI fx_presentation_velocity(void *physics,unsigned char wheel,float value)
{ if(physics!=fx_physics+0x570 || wheel>=4) { fx_bad=TRUE;return; }fx_presentation_speed[wheel]=value;++fx_presentation_calls; }
static void SPAWN_ABI fx_continuous_position(void *physics,const float *position)
{
    if(physics!=fx_physics+0x570 || ((ULONG_PTR)position&15) || !fx_car[0x9361] || fx_addrefs<=fx_releases)fx_bad=TRUE;
    ++fx_position_calls;memcpy(fx_physics+0x40,position,16);
}
static void SPAWN_ABI fx_continuous_orientation(void *physics,const float *basis)
{
    if(physics!=fx_physics+0x570 || ((ULONG_PTR)basis&15) || !fx_car[0x9361] || fx_addrefs<=fx_releases)fx_bad=TRUE;
    ++fx_orientation_calls;memcpy(fx_physics+0x80,basis,48);
}
static void SPAWN_ABI fx_reset(void *car,const void *descriptor)
{
    static const BYTE expected[12]={0,0,0,0,0,1,1,1,1,1,1,1};
    if(car!=fx_car || fx_addrefs<=fx_releases || memcmp(descriptor,expected,12))fx_bad=TRUE;
    ++fx_resets;
    float staging[4]={0,-1250,0,0};memcpy(fx_physics+0x40,staging,16);
}
static void *SPAWN_ABI fx_module_create(void *module,void **out,void *parameters,void *sim,
                                       uint32_t tag,unsigned char a,unsigned char b,const void *label)
{
    if(module!=fx_module || tag!=1)fx_bad=TRUE;
    return fx_factory(sim,out,parameters,a,b,label);
}
static void SPAWN_ABI fx_addref(void *p)
{ if(p==fx_owner)++fx_source_addrefs;else { if(p!=fx_car)fx_bad=TRUE; ++fx_addrefs; } }
static void SPAWN_ABI fx_release(void *p)
{ if(p==fx_owner)++fx_source_releases;else { if(p!=fx_car)fx_bad=TRUE; ++fx_releases; } }
static void SPAWN_ABI fx_release_request(void *p) { if(p!=fx_task)fx_bad=TRUE; ++fx_request_releases; }
static void SPAWN_ABI fx_remove(void *sim,void **p)
{
    if(sim!=fx_sim || *p!=fx_car || fx_addrefs<=fx_releases)fx_bad=TRUE;
    ++fx_removes; memset(fx_car+0x7740,0,8); memset(fx_car+0x7918,0,8);
}
static unsigned char SPAWN_ABI fx_done(void *p)
{ if(p!=fx_weak)fx_bad=TRUE; return fx_weak_complete; }
static void SPAWN_ABI fx_release_unload(void *p)
{ if(p!=fx_unload_task)fx_bad=TRUE;++fx_unload_releases; }
static void *SPAWN_ABI fx_unload(void *manager,void **out,void **car)
{
    if(manager!=fx_sim || *car!=fx_car)fx_bad=TRUE;
    if(fx_car[0x9361]) { ++fx_actor_removals;fx_car[0x9361]=0; }
    ++fx_removes;fx_weak_complete=FALSE;*out=fx_unload_task;return out;
}
static BOOL fx_pulse(Experiment *e, SpawnCommand *out, void *app)
{
    float value=((float (SPAWN_ABI *)(void *,float))e->site)(app,7.25f);
    return value==7.25f && sp_read(e,out);
}
static BOOL sp_ready_position(unsigned,const SpawnCommand *,const float [3],const PoseFrame *,uint64_t);
static BOOL server_spawn_fixture(void)
{
    WCHAR temp[2048],path[2200],old_config[2200]={0},old_host[8]={0};
    GetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",old_config,2200);GetEnvironmentVariableW(L"FH6MP_IS_HOST",old_host,8);
    if(!GetTempPathW(2048,temp) || !GetTempFileNameW(temp,L"FHS",0,path))return FALSE;
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",path);SetEnvironmentVariableW(L"FH6MP_IS_HOST",L"1");
    typeof(net) saved_net=net;typeof(server_spawn) saved_spawn=server_spawn;
    memset(&net,0,sizeof(net));net.socket=INVALID_SOCKET;net.peer=1;net.stream=100;net.remote_stream=200;net.active=TRUE;
    memset(&server_spawn,0,sizeof(server_spawn));
    BOOL ok=WritePrivateProfileStringW(L"server_spawn",L"pose",L"10 20 30 1 0 0 0 0 1 0 0 0 0 1 0",path);
    server_spawn_initialize();ok=ok && server_spawn.host && server_spawn.valid && server_spawn.point.position[0]==10;
    server_spawn_tick();ok=ok && server_spawn.offering && server_spawn.offered_stream==200 && server_spawn.offer_point.position[0]==10;
    server_spawn.point.position[0]=999;server_spawn_tick();ok=ok && server_spawn.offer_point.position[0]==10;
    NetAux ack={.kind=AUX_SPAWN_ACK,.bytes=sizeof(ChatAck)};ChatAck data={1,100,server_spawn.offer_sequence+1};memcpy(ack.data,&data,sizeof(data));
    server_spawn_receive(&ack);ok=ok && server_spawn.offering;
    data.sequence=server_spawn.offer_sequence;memcpy(ack.data,&data,sizeof(data));server_spawn_receive(&ack);ok=ok && !server_spawn.offering;
    server_spawn_tick();ok=ok && !server_spawn.offering;
    net.remote_stream=201;server_spawn_tick();ok=ok && server_spawn.offering && server_spawn.offer_point.position[0]==999;
    server_spawn.host=FALSE;ok=ok && server_spawn_command(NULL,NULL,"/setspawn");
    net.peer=2;net.stream=201;server_spawn.received=FALSE;
    NetSpawn target={.recipient_stream=200,.position={10,20,30},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    NetAux offer={.kind=AUX_SPAWN,.peer=1,.stream=100,.sequence=7,.bytes=sizeof(target)};memcpy(offer.data,&target,sizeof(target));
    server_spawn_receive(&offer);ok=ok && !server_spawn.received;
    target.recipient_stream=201;memcpy(offer.data,&target,sizeof(target));server_spawn_receive(&offer);
    ok=ok && server_spawn.received && !server_spawn.applied && server_spawn.received_sequence==7 && server_spawn.target.position[0]==10;
    target.position[0]=500;++offer.sequence;memcpy(offer.data,&target,sizeof(target));server_spawn_receive(&offer);
    ok=ok && server_spawn.received_sequence==7 && server_spawn.target.position[0]==10;
    WritePrivateProfileStringW(L"server_spawn",L"pose",L"not a pose",path);memset(&server_spawn,0,sizeof(server_spawn));net.peer=1;
    server_spawn_initialize();ok=ok && !server_spawn.valid;
    net=saved_net;server_spawn=saved_spawn;
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",old_config[0] ? old_config:NULL);SetEnvironmentVariableW(L"FH6MP_IS_HOST",old_host[0] ? old_host:NULL);
    DeleteFileW(path);
    puts(ok ? "SESSION_FIXTURE_SAVED_HOST_SPAWN_RECIPIENT_DUPLICATE_ACK_FUTURE_JOIN_POLICY=PASS":"SESSION_FIXTURE_SAVED_HOST_SPAWN_RECIPIENT_DUPLICATE_ACK_FUTURE_JOIN_POLICY=FAIL");return ok;
}
static BOOL session_pause_fixture(void)
{
    BYTE *image=VirtualAlloc(NULL,0xb3c0000,MEM_RESERVE,PAGE_NOACCESS);if(!image)return FALSE;
    const ULONG_PTR pages[]={0xebc000,0x471f000,0xa82a000};BOOL ok=TRUE;
    for(unsigned i=0;i<3;i++)if(!VirtualAlloc(image+pages[i],4096,MEM_COMMIT,PAGE_READWRITE))ok=FALSE;
    if(ok) {
        const BYTE getter[]={0x48,0x8b,0x81,0xd0,1,0,0,0xc3},read_flag[]={0x0f,0xb6,0x58,0x38};
        ULONG_PTR app[64]={0},manager[8]={0},simulation[1]={(ULONG_PTR)image+0x64b0cf0};
        memcpy(image+0xebc210,getter,sizeof(getter));memcpy(image+0x471f0ca,read_flag,sizeof(read_flag));
        *(ULONG_PTR *)(image+0xa82a8c0)=(ULONG_PTR)app;app[0x1d0/8]=(ULONG_PTR)manager;manager[4]=(ULONG_PTR)simulation;
        ok=!session_game_paused(GetCurrentProcess(),(ULONG_PTR)image);
        manager[7]=1;ok=ok && session_game_paused(GetCurrentProcess(),(ULONG_PTR)image);
        manager[7]=0;image[0xebc210]=0;ok=ok && session_game_paused(GetCurrentProcess(),(ULONG_PTR)image);
        image[0xebc210]=getter[0];simulation[0]=0;ok=ok && session_game_paused(GetCurrentProcess(),(ULONG_PTR)image);
    }
    VirtualFree(image,0,MEM_RELEASE);
    printf("SESSION_FIXTURE_NATIVE_PAUSE_UNPAUSED_PAUSED_INVALID_LAYOUT_HIDE=%s\n",ok ? "PASS":"FAIL");return ok;
}
static int sp_fixture(void)
{
    if(!world_network_fixture() || !server_spawn_fixture() || !session_pause_fixture() || air_fixture()!=0)return 1;
    SpawnCommand moved={.remote_motion=1,.target={-7311.442f,157.171f,-2438.964f,0}};
    PoseFrame latest={.count=1,.at={1000},.position={{-7381.666f,158.718f,-2210.600f,0}},.quaternion={{0,0,0,1}}};
    const float actual[3]={-7381.666f,158.718f,-2210.600f},unrelated[3]={0,10,0};
    BOOL ready_race=sp_ready_position(6,&moved,actual,&latest,1000) && !sp_ready_position(4,&moved,actual,&latest,1000) &&
        !sp_ready_position(6,&moved,unrelated,&latest,1000) && !sp_ready_position(6,&moved,actual,NULL,1000);
    moved.playback_frame=latest;ready_race=ready_race && sp_ready_position(6,&moved,actual,NULL,1000);
    puts(ready_race ? "SP_FIXTURE_PEER_JOIN_TELEPORT_BEFORE_HOST_READY_CHECK=PASS":"SP_FIXTURE_PEER_JOIN_TELEPORT_BEFORE_HOST_READY_CHECK=FAIL");
    if(!ready_race)return 1;
    BOOL clock_ok=TRUE;
    for(unsigned rate=0;rate<2;rate++) {
        PoseBuffer buffer={0};pose_buffer_init(&buffer,3000000000ULL);
        for(unsigned i=0;i<1800 && clock_ok;i++) {
            uint64_t arrival=30000000000ULL+i*150000000ULL,source=9000000000ULL+i*(rate ? 49000ULL:51000ULL);
            float position[3]={(float)i*3,0,0},basis[12]={1,0,0,0,0,1,0,0,0,0,1,0},output[4],rotation[12];PoseFrame frame={0};
            clock_ok=pose_buffer_push_timed(&buffer,arrival,source,position,basis) &&
                buffer.samples[buffer.count-1].at<=arrival && pose_buffer_frame(&buffer,arrival,&frame) &&
                pose_frame_sample(&frame,arrival,output,rotation) && (position[0]-output[0])/60.f<.16f;
        }
        if(!rate)clock_ok=clock_ok && buffer.future_clamps>0;
    }
    puts(clock_ok ? "SP_FIXTURE_CLOCK_RATE_ERROR_NO_FUTURE_SAMPLE_NO_ACCUMULATING_DELAY=PASS":"SP_FIXTURE_CLOCK_RATE_ERROR_NO_FUTURE_SAMPLE_NO_ACCUMULATING_DELAY=FAIL");
    if(!clock_ok)return 1;
    BOOL duration_ok=sp_duration_allows(6,86400000) && !sp_hold_expired(6,86400000) &&
        !sp_duration_allows(4,660000) && sp_hold_expired(4,600000) && sp_hold_expired(2,10000);
    puts(duration_ok ? "SP_FIXTURE_MULTIPLAYER_NO_SESSION_TIME_CAP=PASS":"SP_FIXTURE_MULTIPLAYER_NO_SESSION_TIME_CAP=FAIL");
    if(!duration_ok)return 1;
    BOOL watch_ok=sp_cleanup_watch_ms(6,TRUE,FALSE)==1000 && sp_cleanup_watch_ms(6,FALSE,TRUE)==1000 &&
        sp_cleanup_watch_ms(6,TRUE,TRUE)==60000 && sp_cleanup_watch_ms(2,TRUE,FALSE)==60000;
    puts(watch_ok ? "SP_FIXTURE_NORMAL_DISCONNECT_SHORT_DIAGNOSTICS_LONG=PASS":"SP_FIXTURE_NORMAL_DISCONNECT_SHORT_DIAGNOSTICS_LONG=FAIL");
    if(!watch_ok)return 1;
    sp_launcher_stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!sp_launcher_stop)return 1;
    sp_poll_launcher_stop();BOOL control_ok=!InterlockedCompareExchange(&stop_requested,0,0);
    SetEvent(sp_launcher_stop);sp_poll_launcher_stop();
    control_ok=control_ok && InterlockedCompareExchange(&stop_requested,0,0)==1;
    CloseHandle(sp_launcher_stop);sp_launcher_stop=NULL;InterlockedExchange(&stop_requested,0);
    puts(control_ok ? "SP_FIXTURE_LAUNCHER_GRACEFUL_STOP_EVENT=PASS":"SP_FIXTURE_LAUNCHER_GRACEFUL_STOP_EVENT=FAIL");
    if(!control_ok)return 1;
    BOOL was_down=FALSE;
    BOOL keys_ok=sp_hotkey_action(TRUE,FALSE,TRUE,&was_down)==1 &&
        sp_hotkey_action(TRUE,FALSE,TRUE,&was_down)==0 &&
        sp_hotkey_action(FALSE,FALSE,TRUE,&was_down)==0 &&
        sp_hotkey_action(TRUE,FALSE,FALSE,&was_down)==0 &&
        sp_hotkey_action(TRUE,FALSE,TRUE,&was_down)==0 &&
        sp_hotkey_action(FALSE,FALSE,TRUE,&was_down)==0 &&
        sp_hotkey_action(TRUE,FALSE,TRUE,&was_down)==1 &&
        sp_hotkey_action(TRUE,TRUE,TRUE,&was_down)==2;
    printf("SP_FIXTURE_HOTKEY_EDGE_FOCUS_AND_QUIT=%s\n",keys_ok ? "PASS":"FAIL");
    if(!keys_ok)return 1;
    memset(&fx_expected,0,sizeof(fx_expected));
    fx_vehicle_vt[2]=(ULONG_PTR)fx_addref; fx_vehicle_vt[3]=(ULONG_PTR)fx_release;
    fx_task_vt[3]=(ULONG_PTR)fx_release_request; fx_sim_vt[0x88/8]=(ULONG_PTR)fx_remove;
    fx_weak_vt[7]=(ULONG_PTR)fx_done;
    ULONG_PTR weak_vt=(ULONG_PTR)fx_weak_vt,weak=(ULONG_PTR)fx_weak;
    static ULONG_PTR unload_vt[8];unload_vt[3]=(ULONG_PTR)fx_release_unload;
    ULONG_PTR uv=(ULONG_PTR)unload_vt;memcpy(fx_unload_task,&uv,8);memcpy(fx_unload_task+0x10,&weak,8);memcpy(fx_weak,&weak_vt,8);
    fx_sim[0]=(ULONG_PTR)fx_sim_vt;
    fx_module[0]=(ULONG_PTR)fx_module_vt;
    ULONG_PTR vt=(ULONG_PTR)fx_vehicle_vt,sim=(ULONG_PTR)fx_sim,info=(ULONG_PTR)fx_info,taskvt=(ULONG_PTR)fx_task_vt,car=(ULONG_PTR)fx_car;
    memcpy(fx_owner,&vt,8);memcpy(fx_car,&vt,8);memcpy(fx_owner+0x9450,&sim,8);memcpy(fx_car+0x9450,&sim,8);
    memcpy(fx_owner+0x2e0,&info,8);memcpy(fx_task,&taskvt,8);memcpy(fx_task+0x28,&car,8);
    fx_expected=(SpawnCommand){.magic=SPAWN_MAGIC,.app=0x12345678,.simulation=sim,.source_owner=(ULONG_PTR)fx_owner,
        .source_info=info,.vehicle_vt=vt,.task_vt=taskvt,.allocate=fx_alloc,.copy=fx_copy,.destroy=fx_destroy,
        .free=fx_free,.factory=fx_factory,.deadline=UINT64_MAX,.target={10,20,30,0},.simulation_vt=(ULONG_PTR)fx_sim_vt,
        .loader_manager=sim,.unload=fx_unload,.car_module=(ULONG_PTR)fx_module,
        .car_module_vt=(ULONG_PTR)fx_module_vt,.module_create=fx_module_create};
    memcpy(fx_car+0x2e0,&info,8);
    memcpy(fx_expected.label,"FH6MP",6); uint64_t len=5,cap=15;
    memcpy(fx_expected.label+16,&len,8); memcpy(fx_expected.label+24,&cap,8);
    static BYTE original_info[sizeof(fx_info)]; memcpy(original_info,fx_info,sizeof(fx_info));
    BYTE body[]={0x48,0x89,0x5c,0x24,0x18,0x0f,0x28,0xc1,0xc3};
    BYTE *function=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE); DWORD old;
    if (!function)return 1;memcpy(function,body,sizeof(body));VirtualProtect(function,4096,PAGE_EXECUTE_READ,&old);
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),.site=(ULONG_PTR)function};
    BOOL ok=sp_allocate(&e,&fx_expected) && sp_patch(&e,TRUE,NULL);SpawnCommand c;
    if(ok)ok=sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)0x11111111) && c.state==SP_CREATE && !fx_factories;
    puts(ok ? "SP_FIXTURE_WRONG_RECEIVER=PASS" : "SP_FIXTURE_WRONG_RECEIVER=FAIL");
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING && fx_allocs==1 && fx_copies==1 && fx_destroys==1 && fx_frees==1 && !fx_addrefs;
    puts(ok ? "SP_FIXTURE_CREATE_COPY_OWNERSHIP=PASS" : "SP_FIXTURE_CREATE_COPY_OWNERSHIP=FAIL");
    unsigned load=6;memcpy(fx_task+0x20,&load,4);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING && !fx_addrefs;
    load=12;memcpy(fx_task+0x20,&load,4);uint64_t dummy=1;memcpy(fx_car+0x7740,&dummy,8);memcpy(fx_car+0x7918,&dummy,8);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY && fx_addrefs==1 && fx_request_releases==1 && !c.request;
    puts(ok ? "SP_FIXTURE_WAIT_COMPLETE_RETAIN_BEFORE_RELEASE=PASS" : "SP_FIXTURE_WAIT_COMPLETE_RETAIN_BEFORE_RELEASE=FAIL");
    uint64_t held_ticks=c.ticks;
    if(ok)ok=sp_unpatch(&e) && equal_memory(e.process,e.site,spawn_original,5) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.ticks==held_ticks && c.car==fx_car &&
        fx_addrefs==1 && fx_releases==0 && sp_patch(&e,TRUE,NULL);
    puts(ok ? "SP_FIXTURE_UNPATCH_WHILE_RETAINED_REINSTALL_FOR_REMOVAL=PASS" : "SP_FIXTURE_UNPATCH_WHILE_RETAINED_REINSTALL_FOR_REMOVAL=FAIL");
    if(ok)ok=sp_state(&e,SP_REMOVE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING && !c.car &&
        fx_removes==1 && fx_releases==1 && !memcmp(fx_info,original_info,sizeof(fx_info)) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING && !fx_unload_releases;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.unload_request && c.unload_complete==1 && fx_unload_releases==1;
    puts(ok ? "SP_FIXTURE_REMOVE_RELEASE_SOURCE_UNCHANGED=PASS" : "SP_FIXTURE_REMOVE_RELEASE_SOURCE_UNCHANGED=FAIL");
    fx_no_alloc=TRUE;
    if(ok)ok=sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_FAILED && c.error==2 && fx_factories==1;
    fx_no_alloc=FALSE;
    puts(ok ? "SP_FIXTURE_ALLOCATION_FAILURE=PASS" : "SP_FIXTURE_ALLOCATION_FAILURE=FAIL");
    if(ok)ok=sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING;
    unsigned cancel=1;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        c.state==SP_UNLOADING && !c.request && fx_request_releases==2 && fx_addrefs==1 && fx_removes==2;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && fx_unload_releases==2;
    puts(ok ? "SP_FIXTURE_PENDING_CANCEL_NO_EARLY_SHUTDOWN=PASS" : "SP_FIXTURE_PENDING_CANCEL_NO_EARLY_SHUTDOWN=FAIL");
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected));
    uint64_t bad_info=1;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,source_info),&bad_info,8) && sp_state(&e,SP_CREATE) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_FAILED && c.error==1 && fx_factories==2;
    puts(ok ? "SP_FIXTURE_STALE_SOURCE_REFUSED=PASS" : "SP_FIXTURE_STALE_SOURCE_REFUSED=FAIL");
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected));
    memcpy(fx_car+0x7740,&dummy,8);memcpy(fx_car+0x7918,&dummy,8);
    if(ok)ok=sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY;
    uint64_t expired=0;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,deadline),&expired,8) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        c.state==SP_UNLOADING && fx_removes==3 && fx_releases==2;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && fx_unload_releases==3;
    puts(ok ? "SP_FIXTURE_DEAD_HOST_LEASE_REMOVES_CAR=PASS" : "SP_FIXTURE_DEAD_HOST_LEASE_REMOVES_CAR=FAIL");
    /* Exercise the new source selection and state-13 cleanup through the real
     * generated command, with separate source/created-object reference counts. */
    fx_source_entries[0]=(ULONG_PTR)fx_owner;
    fx_source_vector[0]=(ULONG_PTR)fx_source_entries;
    fx_source_vector[1]=fx_source_vector[2]=(ULONG_PTR)(fx_source_entries+1);
    fx_sim[0xd0/8]=(ULONG_PTR)fx_source_vector;
    memcpy(fx_owner+0x2d8,&info,8);
    memcpy(fx_owner+0x7740,&dummy,8);memcpy(fx_owner+0x7918,&dummy,8);fx_owner[0x300]=1;
    uint16_t source_slot=16;uint32_t source_class=2;
    memcpy(fx_info+0x304,&source_slot,2);memcpy(fx_info+0x6b4,&source_class,4);
    memcpy(original_info,fx_info,sizeof(fx_info));
    fx_expected.select_traffic_source=1;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING &&
        c.source_owner==(ULONG_PTR)fx_owner && fx_source_addrefs==1 && fx_source_releases==1 &&
        !memcmp(fx_info,original_info,sizeof(fx_info));
    puts(ok ? "SP_FIXTURE_TRAFFIC_SOURCE_RETAIN_COPY_RELEASE=PASS" : "SP_FIXTURE_TRAFFIC_SOURCE_RETAIN_COPY_RELEASE=FAIL");
    uint32_t no_slot=13;memcpy(fx_task+0x20,&no_slot,4);
    unsigned removals_before=fx_removes;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING && c.error==11 &&
        !c.request && fx_removes==removals_before+1;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.unload_request;
    puts(ok ? "SP_FIXTURE_NO_SLOT_UNLOADS_WITHOUT_WAIT=PASS" : "SP_FIXTURE_NO_SLOT_UNLOADS_WITHOUT_WAIT=FAIL");
    fx_source_vector[1]=fx_source_vector[0];unsigned factories_before=fx_factories;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_FAILED &&
        c.error==10 && fx_factories==factories_before && fx_source_addrefs==fx_source_releases;
    puts(ok ? "SP_FIXTURE_NO_TRAFFIC_REFUSES_WITHOUT_FACTORY=PASS" : "SP_FIXTURE_NO_TRAFFIC_REFUSES_WITHOUT_FACTORY=FAIL");
    fx_source_vector[1]=fx_source_vector[2];
    ULONG_PTR physics=(ULONG_PTR)(fx_physics+0x570),physics_vt=(ULONG_PTR)fx_physics_vt;
    memcpy(fx_physics+0x570,&physics_vt,8);memcpy(fx_car+0x7740,&physics,8);
    fx_expected.place=fx_place;fx_expected.physics_vt=physics_vt;fx_expected.clock_frequency=1000000000000ULL;
    uint32_t loaded=12;memcpy(fx_task+0x20,&loaded,4);
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING && fx_placements==1 &&
        c.placement_calls==1 && !memcmp(c.observed,fx_expected.target,16) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_placements==1 &&
        !memcmp(fx_info,original_info,sizeof(fx_info));
    puts(ok ? "SP_FIXTURE_PLACE_LOADED_CAR_ONCE_SOURCE_UNCHANGED=PASS" : "SP_FIXTURE_PLACE_LOADED_CAR_ONCE_SOURCE_UNCHANGED=FAIL");
    if(ok)ok=sp_state(&e,SP_REMOVE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_LOADING;
    float wrong_position=999;memcpy(fx_created_info+0x3f0,&wrong_position,4);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVE && c.error==12 &&
        fx_placements==1 && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_CHANGED_PLACEMENT_REFUSED_AND_UNLOADED=PASS" : "SP_FIXTURE_CHANGED_PLACEMENT_REFUSED_AND_UNLOADED=FAIL");
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING;
    float staging[4]={0,-1200,0,0};memcpy(fx_physics+0x40,staging,16);
    unsigned placements_before=fx_placements;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING;
    memcpy(fx_physics+0x40,fx_expected.target,16);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY &&
        fx_placements==placements_before && !memcmp(c.placement_after,fx_expected.target,16);
    puts(ok ? "SP_FIXTURE_DEFERRED_POSITION_SETTLES_WITHOUT_REPLACEMENT=PASS" : "SP_FIXTURE_DEFERRED_POSITION_SETTLES_WITHOUT_REPLACEMENT=FAIL");
    if(ok)ok=sp_state(&e,SP_REMOVE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING;
    memcpy(fx_physics+0x40,staging,16);uint64_t elapsed_start=0;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,placement_started),&elapsed_start,8) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVE && c.error==13 &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_UNSETTLED_POSITION_TIMEOUT_UNLOADS=PASS" : "SP_FIXTURE_UNSETTLED_POSITION_TIMEOUT_UNLOADS=FAIL");
    fx_traffic_manager=(ULONG_PTR)fx_sim;uint32_t traffic_type=2;
    memcpy(fx_car+0x78e8,&traffic_type,4);
    fx_expected.activate=fx_activate;
    fx_expected.reset=fx_reset;
    fx_expected.traffic_manager_global=(ULONG_PTR)&fx_traffic_manager;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        c.activation_calls==1 && c.active_after==1 && fx_activations==1 && c.reset_calls==1 && fx_resets==1;
    cancel=1;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVE &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING &&
        fx_activations==1 && fx_actor_removals==1 && !fx_car[0x9361];
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_PLACE_BEFORE_ACTIVATE_ONCE_CANCEL_UNLOADS_ACTOR=PASS" : "SP_FIXTURE_PLACE_BEFORE_ACTIVATE_ONCE_CANCEL_UNLOADS_ACTOR=FAIL");
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY;
    memcpy(fx_physics+0x40,staging,16);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVE && c.error==15 &&
        c.activation_calls==1 && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING &&
        fx_actor_removals==2;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED;
    puts(ok ? "SP_FIXTURE_READY_POSITION_LOSS_REMOVES_ACTOR=PASS" : "SP_FIXTURE_READY_POSITION_LOSS_REMOVES_ACTOR=FAIL");
    fx_traffic_manager=0;unsigned activations_before=fx_activations;placements_before=fx_placements;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVE && c.error==14 &&
        fx_activations==activations_before && fx_placements==placements_before &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED;
    puts(ok ? "SP_FIXTURE_MISSING_TRAFFIC_MANAGER_REFUSES_AND_UNLOADS=PASS" : "SP_FIXTURE_MISSING_TRAFFIC_MANAGER_REFUSES_AND_UNLOADS=FAIL");
    fx_expected.place=NULL;fx_expected.activate=NULL;fx_expected.reset=NULL;fx_expected.physics_placement=1;
    memcpy(fx_physics+0x40,staging,16);placements_before=fx_placements;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        c.placement_calls==0 && c.reset_calls==0 && fx_placements==placements_before &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING;
    memcpy(fx_physics+0x40,fx_expected.target,16);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY &&
        sp_state(&e,SP_REMOVE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_EXTERNAL_PHYSICS_HANDOFF_NO_APP_PLACEMENT=PASS" : "SP_FIXTURE_EXTERNAL_PHYSICS_HANDOFF_NO_APP_PLACEMENT=FAIL");
    fx_expected.physics_placement=0;fx_expected.descriptor_type_override=8;
    fx_expected.place=fx_place;fx_expected.activate=fx_activate;fx_traffic_manager=(ULONG_PTR)fx_sim;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        *(uint32_t *)(fx_created_info+0x6b4)==7 && !memcmp(fx_info,original_info,sizeof(fx_info)) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_PLACING &&
        c.activation_calls==1 && c.placement_calls==1 && c.reset_calls==0 &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY &&
        sp_state(&e,SP_REMOVE) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_NATIVE_NO_DRIVER_TYPE_COPY_PLACE_ACTIVATE_UNLOAD=PASS" : "SP_FIXTURE_NATIVE_NO_DRIVER_TYPE_COPY_PLACE_ACTIVATE_UNLOAD=FAIL");
    /* A pending pose is consumed once, on the retained extra car. The next
     * update must tolerate movement beyond the original placement radius. */
    fx_expected.remote_motion=1;fx_expected.move=fx_move;
    fx_expected.remote_target[0]=100;fx_expected.remote_target[1]=20;fx_expected.remote_target[2]=30;
    fx_expected.remote_basis[0]=fx_expected.remote_basis[5]=fx_expected.remote_basis[10]=1;
    if(ok)ok=write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY;
    unsigned pending=1;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,pose_state),&pending,4) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.pose_state==3 && c.pose_applied==1 && fx_moves==1 &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY && fx_moves==1;
    puts(ok ? "SP_FIXTURE_REMOTE_POSE_ALIGNED_ONCE_EXTRA_CAR_ONLY=PASS":"SP_FIXTURE_REMOTE_POSE_ALIGNED_ONCE_EXTRA_CAR_ONLY=FAIL");
    cancel=1;
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,pose_state),&pending,4) &&
        sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        c.state==SP_UNLOADING && fx_moves==1;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_REMOTE_CANCEL_SKIPS_MOVE_AND_UNLOADS=PASS":"SP_FIXTURE_REMOTE_CANCEL_SKIPS_MOVE_AND_UNLOADS=FAIL");
    /* One pair of buffered samples must animate on multiple native updates,
     * without receiving or publishing another packet between those frames. */
    fx_expected.smooth_motion=1;fx_expected.coast_set_velocity=fx_coast;
    fx_expected.window_coast=1;fx_expected.coast_velocity[0]=1;
    uint64_t hz=calibrate_tsc(),stamp=air_read_tsc();
    fx_expected.pending_frame.count=3;
    for(unsigned i=0;i<3;i++) {
        for(unsigned j=0;j<4;j++)fx_expected.pending_frame.position[i][j]=fx_expected.target[j];
        fx_expected.pending_frame.position[i][0]+=i*10;
        fx_expected.pending_frame.quaternion[i][3]=1;
        fx_expected.pending_frame.at[i]=stamp-hz/20+i*hz/10;
    }
    unsigned moves_before=fx_moves;
    if(ok)ok=hz && write_exact(e.process,e.allocation+SPAWN_CONTEXT,&fx_expected,sizeof(fx_expected)) &&
        sp_state(&e,SP_CREATE) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY &&
        sp_field(&e,offsetof(SpawnCommand,pose_state),&pending,4) && fx_pulse(&e,&c,(void *)fx_expected.app) &&
        c.pose_state==3 && c.pose_applied==1;
    float first_position=*(float *)(fx_physics+0x40);Sleep(20);
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_READY && c.pose_applied==2 &&
        fx_moves==moves_before+2 && *(float *)(fx_physics+0x40)>first_position+.1f;
    if(ok)ok=fx_coast_calls==2 && c.coast_updates==2;
    puts(ok ? "SP_FIXTURE_SMOOTH_NATIVE_FRAMES_BETWEEN_PACKETS=PASS":"SP_FIXTURE_SMOOTH_NATIVE_FRAMES_BETWEEN_PACKETS=FAIL");
    if(ok)ok=sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4) &&
        fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_UNLOADING && fx_moves==moves_before+2 && fx_coast_calls==2;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_pulse(&e,&c,(void *)fx_expected.app) && c.state==SP_REMOVED && !c.car && !c.unload_request;
    puts(ok ? "SP_FIXTURE_COAST_EXTRA_BODY_ONLY_AND_CANCEL_SAFE=PASS":"SP_FIXTURE_COAST_EXTRA_BODY_ONLY_AND_CANCEL_SAFE=FAIL");
    puts(ok ? "SP_FIXTURE_SMOOTH_CANCEL_STOPS_FRAME_UPDATES=PASS":"SP_FIXTURE_SMOOTH_CANCEL_STOPS_FRAME_UPDATES=FAIL");

    IntegrityGuard g={0};BOOL cleaned=sp_cleanup(&e,&g);
    printf("SP_FIXTURE=%s cleanup=%s native_abi=%s\n",ok && cleaned && !fx_bad ? "PASS" : "FAIL",cleaned ? "PASS" : "FAIL",fx_bad ? "FAIL" : "PASS");
    VirtualFree(function,0,MEM_RELEASE);return ok && cleaned && !fx_bad ? 0:1;
}

