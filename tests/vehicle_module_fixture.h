#pragma once
/* Research-only relocated-module/model/map/join checks. Requires the guarded
 * lifecycle fixture and shared vehicle host adapter in this translation unit. */
static unsigned fx_module_calls;
static uint64_t SPAWN_ABI fx_module_post(void *module,float dt)
{
    if(module!=fx_module || dt!=7.25f)fx_bad=TRUE;
    ++fx_module_calls;return UINT64_C(0x123456789abcdef0);
}
static BOOL fx_module_pulse(Experiment *e,SpawnCommand *c)
{
    ULONG_PTR *table=(ULONG_PTR *)fx_module[0];
    uint64_t result=((uint64_t (SPAWN_ABI *)(void *,float))table[7])(fx_module,7.25f);
    return result==UINT64_C(0x123456789abcdef0) && sp_read(e,c);
}
static ULONG_PTR fx_world_table[66],fx_world_module[1];
static unsigned fx_world_calls;
static uint64_t SPAWN_ABI fx_world_post(void *module,float dt)
{
    if(module!=fx_world_module || dt!=7.25f)fx_bad=TRUE;
    ++fx_world_calls;return UINT64_C(0x8877665544332211);
}
static BOOL fx_independent_world_route(Experiment *primary,const SpawnCommand *initial)
{
    ULONG_PTR primary_vtable=fx_module[0],primary_allocation=primary->allocation;
    memset(fx_world_table,0,sizeof(fx_world_table));fx_world_table[22]=(ULONG_PTR)fx_world_post;
    fx_world_module[0]=(ULONG_PTR)(fx_world_table+1);fx_world_calls=0;
    ModuleRoute secondary={.callback_slot=21};
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),.site=primary->site,.module_route_context=&secondary};
    SpawnCommand command=*initial;command.state=SP_IDLE;command.car_module=(ULONG_PTR)fx_world_module;
    command.car_module_vt=fx_world_module[0];command.requested_car_id=0;command.remote_api=NULL;
    BOOL ok=module_allocate(&e,&command) && module_patch(&e,TRUE,NULL);
    if(ok) {
        ULONG_PTR *table=(ULONG_PTR *)fx_world_module[0];
        uint64_t result=((uint64_t (SPAWN_ABI *)(void *,float))table[21])(fx_world_module,7.25f);
        SpawnCommand observed;
        ok=result==UINT64_C(0x8877665544332211) && fx_world_calls==1 && sp_read(&e,&observed) && observed.ticks==1 &&
            fx_module[0]==primary_vtable && primary->allocation==primary_allocation && module_route.owner==(ULONG_PTR)fx_module;
    }
    IntegrityGuard guard={0};BOOL cleaned=!e.allocation || sp_cleanup(&e,&guard);
    ok=ok && cleaned && fx_world_module[0]==(ULONG_PTR)(fx_world_table+1) && fx_module[0]==primary_vtable && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_INDEPENDENT_WORLD_AND_PLAYER_ROUTES=PASS":"MODULE_FIXTURE_INDEPENDENT_WORLD_AND_PLAYER_ROUTES=FAIL");
    return ok;
}
static ULONG_PTR fx_builder_vt[9],fx_builder[1],fx_database,fx_database_vt[4],fx_hub_pointer;
static unsigned fx_database_refs,fx_database_retains,fx_database_releases;
static void SPAWN_ABI fx_database_retain(void *database)
{
    if(database!=&fx_database || fx_database_refs!=1)fx_bad=TRUE;
    ++fx_database_refs;++fx_database_retains;
}
static void SPAWN_ABI fx_database_release(void *database)
{
    if(database!=&fx_database || fx_database_refs!=2)fx_bad=TRUE;
    --fx_database_refs;++fx_database_releases;
}
static BYTE fx_hub[0x168],fx_remote_resource[0x200];
static unsigned fx_names,fx_string_frees,fx_stock_loads;
static void *SPAWN_ABI fx_model_name(void *builder,void *out,uint32_t id)
{
    ++fx_names;if(builder!=fx_builder)fx_bad=TRUE;
    memset(out,0,32);((uint64_t *)out)[3]=15;
    if(id==1215) { memcpy(out,"ALT_Car_01",11);((uint64_t *)out)[2]=10; }
    if(id==888) { memcpy(out,"NUL_Car_00",11);((uint64_t *)out)[2]=10; }
    return out;
}
static void SPAWN_ABI fx_string_destroy(void *value)
{ ++fx_string_frees;memset(value,0,32); }
static void *SPAWN_ABI fx_string_assign(void *out,const char *value,uint64_t size)
{
    if(size!=10 || memcmp(value,"ALT_Car_01",10))fx_bad=TRUE;
    memset(out,0,32);memcpy(out,value,size);((uint64_t *)out)[2]=size;((uint64_t *)out)[3]=15;return out;
}
static void SPAWN_ABI fx_stock_upgrades(void *data) { memset(data,0,0x250); }
static void SPAWN_ABI fx_stock_parts(void *data,void **database,uint32_t id)
{
    if(*database!=&fx_database || id!=1215)fx_bad=TRUE;
    *(uint32_t *)data=0x12345678;
    /* Native 0x7eb190 consumes this reference via its vtable +0x18.
     * Leave the pointer intact, matching the real callee's dangling temporary. */
    fx_database_release(*database);
}
static void SPAWN_ABI fx_stock_data(void *data,uint32_t id,const void *guid,int32_t priority,unsigned char flag)
{
    if(id!=1215 || ((uint64_t *)guid)[0] || ((uint64_t *)guid)[1] || priority!=0x7fffffff || flag)fx_bad=TRUE;
    ++fx_stock_loads;memcpy(fx_remote_resource+0x8c,&id,4);((void **)data)[1]=fx_remote_resource;
}
static ULONG_PTR fx_stream_vt[4];
static unsigned fx_payloads,fx_stream_releases,fx_resource_loads,fx_livery_renders;
static ULONG_PTR fx_resource_manager=(ULONG_PTR)fx_hub;
static BOOL fx_resource_fail;
static void SPAWN_ABI fx_stream_ref(void *stream) { ++((uint32_t *)stream)[2]; }
static void SPAWN_ABI fx_stream_release(void *stream)
{
    if(--((uint32_t *)stream)[2])return;
    ++fx_stream_releases;HeapFree(GetProcessHeap(),0,((void **)stream)[0x30/8]);HeapFree(GetProcessHeap(),0,stream);
}
static void *SPAWN_ABI fx_memory_stream(void *out,uint64_t size,unsigned char flag)
{
    if(size!=24 || flag!=1)fx_bad=TRUE;
    memset(out,0,0x78);((ULONG_PTR *)out)[0]=(ULONG_PTR)fx_stream_vt;
    ((void **)out)[0x30/8]=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,(SIZE_T)size);return out;
}
static void SPAWN_ABI fx_payload_load(void *out,void *name,void *stream_ref)
{
    ++fx_payloads;void *stream=*(void **)stream_ref;
    if(*(uint64_t *)((BYTE *)name+0x10)!=10 || memcmp(name,"ALT_Car_01",10) ||
       *(uint64_t *)((BYTE *)stream+0x38)!=24 || *(uint64_t *)((BYTE *)stream+0x40)!=0 ||
       memcmp(((void **)stream)[0x30/8],"vlrc",4))fx_bad=TRUE;
    ((void **)out)[1]=fx_remote_resource;fx_stream_release(stream);
}
static void SPAWN_ABI fx_resource_load(void *manager,void *resource,int32_t priority)
{
    ++fx_resource_loads;
    if(manager!=fx_hub || resource!=fx_remote_resource || priority!=0x7fffffff || !fx_payloads)fx_bad=TRUE;
    ULONG_PTR render=fx_resource_fail ? 0:1;memcpy(fx_remote_resource+0x120,&render,8);
}
static void SPAWN_ABI fx_livery_render(void *livery,unsigned char dirty)
{
    ++fx_livery_renders;
    if(livery!=fx_remote_resource+0xd0 || dirty!=1 || !fx_resource_loads ||
       !*(ULONG_PTR *)(fx_remote_resource+0x120) || fx_resource_fail)fx_bad=TRUE;
}
static BOOL fx_custom_import(Experiment *e,const SpawnCommand *initial)
{
    RemoteModelApi api={.builder=(ULONG_PTR)fx_builder,.builder_vt=(ULONG_PTR)fx_builder_vt,
        .database_global=(ULONG_PTR)&fx_hub_pointer,.name=fx_model_name,.string_destroy=fx_string_destroy,
        .assign=fx_string_assign,.stock_upgrades=fx_stock_upgrades,.stock_parts=fx_stock_parts,.stock_data=fx_stock_data,
        .memory_stream=fx_memory_stream,.payload_load=fx_payload_load,.resource_load=fx_resource_load,
        .resource_manager_global=(ULONG_PTR)&fx_resource_manager,.livery_render=fx_livery_render};
    memcpy(api.cache_name,"ALT_Car_01",11);
    fx_stream_vt[2]=(ULONG_PTR)fx_stream_ref;fx_stream_vt[3]=(ULONG_PTR)fx_stream_release;
    BYTE spec[CAR_SPEC_BASE+24]={0};CarSpecHeader *header=(CarSpecHeader *)spec;
    memcpy(header->magic,"FH6SPEC1",8);header->version=1;header->car_id=1215;header->parts_bytes=CAR_PART_BYTES;header->appearance_bytes=24;header->flags=1;
    *(uint32_t *)(spec+CAR_SPEC_HEADER)=1215;*(uint32_t *)(spec+CAR_SPEC_HEADER+0xc)=12345;
    memcpy(spec+CAR_SPEC_BASE,"vlrc",4);*(uint32_t *)(spec+CAR_SPEC_BASE+4)=2;*(uint32_t *)(spec+CAR_SPEC_BASE+16)=1215;
    SpawnCommand c=*initial;c.requested_car_id=1215;c.remote_api=&api;c.remote_spec=spec;c.remote_spec_bytes=sizeof(spec);
    fx_stream_alloc=TRUE;
    BOOL ok=car_spec_valid(spec,sizeof(spec)) && sp_allocate(e,&c) && sp_patch(e,TRUE,NULL) && sp_state(e,SP_CREATE);
    for(unsigned i=0;ok && i<7;i++)ok=fx_module_pulse(e,&c);
    ok=ok && c.state==SP_READY && !fx_bad && fx_payloads==1 && fx_stream_releases==1 && fx_resource_loads==1 && fx_livery_renders==1 &&
        *(uint32_t *)(fx_created_info+0xc)==12345 && module_route.spec_allocation!=0;
    puts(ok ? "MODULE_FIXTURE_PORTABLE_PARTS_LIVERY_NATIVE_STREAM_OWNERSHIP=PASS":"MODULE_FIXTURE_PORTABLE_PARTS_LIVERY_NATIVE_STREAM_OWNERSHIP=FAIL");
    if(ok)ok=sp_state(e,SP_REMOVE) && fx_module_pulse(e,&c) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;if(ok)ok=fx_module_pulse(e,&c) && c.state==SP_REMOVED;
    uint32_t before=fx_factories;fx_resource_fail=TRUE;
    if(ok)ok=sp_state(e,SP_CREATE) && fx_module_pulse(e,&c) && c.state==SP_FAILED && c.error==22 && fx_factories==before && fx_livery_renders==1 && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_UNREADY_LIVERY_REFUSED_BEFORE_FACTORY=PASS":"MODULE_FIXTURE_UNREADY_LIVERY_REFUSED_BEFORE_FACTORY=FAIL");
    fx_resource_fail=FALSE;fx_stream_alloc=FALSE;return ok;
}

static BOOL fx_remote_models(Experiment *e,const SpawnCommand *initial)
{
    fx_builder[0]=(ULONG_PTR)fx_builder_vt;fx_hub_pointer=(ULONG_PTR)fx_hub;
    fx_database_vt[0x10/8]=(ULONG_PTR)fx_database_retain;
    fx_database_vt[0x18/8]=(ULONG_PTR)fx_database_release;
    fx_database=(ULONG_PTR)fx_database_vt;fx_database_refs=1;
    void *database=&fx_database;memcpy(fx_hub+0x160,&database,8);
    RemoteModelApi api={.builder=(ULONG_PTR)fx_builder,.builder_vt=(ULONG_PTR)fx_builder_vt,
        .database_global=(ULONG_PTR)&fx_hub_pointer,.name=fx_model_name,.string_destroy=fx_string_destroy,
        .assign=fx_string_assign,.stock_upgrades=fx_stock_upgrades,.stock_parts=fx_stock_parts,.stock_data=fx_stock_data};
    SpawnCommand command=*initial;command.requested_car_id=999999;command.remote_api=&api;
    uint32_t local_id=4222;memcpy(fx_info,&local_id,4);
    BYTE source[sizeof(fx_info)];memcpy(source,fx_info,sizeof(source));
    unsigned factories=fx_factories;
    BOOL ok=sp_allocate(e,&command) && sp_patch(e,TRUE,NULL) && sp_state(e,SP_CREATE);
    SpawnCommand c;
    if(ok)ok=fx_module_pulse(e,&c) && c.state==SP_FAILED && c.error==17 && !c.request && !c.car &&
        fx_factories==factories && fx_names==1 && !fx_stock_loads && !memcmp(fx_info,source,sizeof(source));
    puts(ok ? "MODULE_FIXTURE_UNKNOWN_REMOTE_ID_REFUSED_BEFORE_FACTORY=PASS":"MODULE_FIXTURE_UNKNOWN_REMOTE_ID_REFUSED_BEFORE_FACTORY=FAIL");
    uint32_t id=888,zero=0;
    if(ok)ok=sp_field(e,offsetof(SpawnCommand,requested_car_id),&id,4) && sp_field(e,offsetof(SpawnCommand,error),&zero,4) && sp_state(e,SP_CREATE) &&
        fx_module_pulse(e,&c) && c.state==SP_FAILED && c.error==17 && fx_factories==factories && !fx_stock_loads;
    puts(ok ? "MODULE_FIXTURE_PLACEHOLDER_MODEL_REFUSED=PASS":"MODULE_FIXTURE_PLACEHOLDER_MODEL_REFUSED=FAIL");
    ok=ok && fx_database_refs==1 && !fx_database_retains && !fx_database_releases;
    id=1215;
    if(ok)ok=sp_field(e,offsetof(SpawnCommand,requested_car_id),&id,4) && sp_field(e,offsetof(SpawnCommand,error),&zero,4) && sp_state(e,SP_CREATE);
    for(unsigned i=0;ok && i<7;i++)ok=fx_module_pulse(e,&c);
    ok=ok && c.state==SP_READY && !c.error && fx_factories==factories+1 && fx_stock_loads==1 && fx_string_frees==3 &&
        *(uint32_t *)fx_created_info==1215 && *(uint32_t *)(fx_created_info+0xc)==0x12345678 &&
        !strcmp(c.resolved_model,"ALT_Car_01") && !strcmp((char *)fx_created_info+0x310,"ALT_Car_01") &&
        !strcmp((char *)fx_created_info+0x330,"ALT_Car_01") && !memcmp(fx_info,source,sizeof(source)) && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_REMOTE_MODEL_STOCK_PARTS_SOURCE_UNCHANGED=PASS":"MODULE_FIXTURE_REMOTE_MODEL_STOCK_PARTS_SOURCE_UNCHANGED=FAIL");
    if(ok)ok=sp_state(e,SP_REMOVE) && fx_module_pulse(e,&c) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_module_pulse(e,&c) && c.state==SP_REMOVED && !c.car && !c.request && !c.unload_request && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_REMOTE_MODEL_NATIVE_UNLOAD=PASS":"MODULE_FIXTURE_REMOTE_MODEL_NATIVE_UNLOAD=FAIL");
    /* Exercise the actual mapped preparer repeatedly. A borrowed-pointer
     * regression must fail even when a database has other surviving owners. */
    for(unsigned i=0;ok && i<64;i++) {
        void *parameters=c.allocate(0x6e0);
        if(!parameters) { ok=FALSE;break; }
        c.copy(parameters,fx_info);
        int error=c.prepare_remote(&c,parameters);
        c.destroy(parameters);
        c.free(parameters,0x6e0);
        ok=!error && !fx_bad && fx_database_refs==1 &&
            fx_database_retains==fx_database_releases && !memcmp(fx_info,source,sizeof(source));
    }
    ok=ok && fx_database_refs==1 && fx_database_retains==65 && fx_database_releases==65;
    puts(ok ? "MODULE_FIXTURE_DATABASE_65_CONSUMED_REFERENCES_BALANCED=PASS":"MODULE_FIXTURE_DATABASE_65_CONSUMED_REFERENCES_BALANCED=FAIL");
    return ok;
}

static BOOL fx_continuous_module(Experiment *e,const SpawnCommand *initial,unsigned reference)
{
    SpawnCommand command=*initial,c;command.remote_motion=command.smooth_motion=1;
    command.move=(SpMove)(ULONG_PTR)(reference ? reference+1:1);command.pending_frame=fx_expected.pending_frame;
    fx_physics_vt[0x590/8]=(ULONG_PTR)fx_continuous_position;fx_physics_vt[0x600/8]=(ULONG_PTR)fx_continuous_orientation;
    BYTE source[sizeof(fx_info)];memcpy(source,fx_info,sizeof(source));
    static _Alignas(16) BYTE reference_body[0x8000],reference_before[0x8000];
    unsigned presentation_calls=fx_presentation_calls;
    ULONG_PTR old_vector=fx_sim[0xd0/8],old_physics=0;
    memcpy(&old_physics,fx_owner+0x7740,8);
    if(reference) {
        ULONG_PTR source_physics=(ULONG_PTR)reference_body+0x570,vt=(ULONG_PTR)fx_physics_vt;
        memcpy(reference_body+0x570,&vt,8);memcpy(fx_owner+0x7740,&source_physics,8);
        const float p[4]={100,200,300,0},b[12]={1,0,0,0,0,1,0,0,0,0,1,0};
        memcpy(reference_body+0x40,p,16);memcpy(reference_body+0x80,b,48);
        if(reference>=2) {
            uint32_t count=4;float steer=.25f,rpm=300;
            memcpy((void *)(source_physics+0x6810),&count,4);
            memcpy((void *)(source_physics+0x21a8),&steer,4);memcpy((void *)(source_physics+0x1b0),&rpm,4);
            for(unsigned i=0;i<4;i++) {
                float phase=(float)i-.5f,speed=(float)i*5;
                memcpy((void *)(source_physics+0x253c+i*0xac0),&phase,4);
                memcpy((void *)(source_physics+0x2540+i*0xac0),&speed,4);
            }
            fx_physics_vt[0x208/8]=(ULONG_PTR)fx_wheel_count;
            fx_physics_vt[0x668/8]=(ULONG_PTR)fx_presentation_engine;
            fx_physics_vt[0x1358/8]=(ULONG_PTR)fx_presentation_steering;
            fx_physics_vt[0x928/8]=(ULONG_PTR)fx_presentation_angle;
            fx_physics_vt[0x950/8]=(ULONG_PTR)fx_presentation_velocity;
            memcpy(reference_before,reference_body,sizeof(reference_body));
        }
        fx_source_entries[0]=(ULONG_PTR)fx_owner;fx_source_vector[0]=(ULONG_PTR)fx_source_entries;
        fx_source_vector[1]=fx_source_vector[2]=(ULONG_PTR)fx_source_entries+8;fx_sim[0xd0/8]=(ULONG_PTR)fx_source_vector;
    }
    unsigned moves=fx_moves,positions=fx_position_calls,orientations=fx_orientation_calls,pending=1,cancel=1;
    unsigned source_adds=fx_source_addrefs,source_releases=fx_source_releases;
    BOOL ok=sp_allocate(e,&command) && sp_patch(e,TRUE,NULL) && sp_state(e,SP_CREATE);
    for(unsigned i=0;ok && i<7;i++)ok=fx_module_pulse(e,&c);
    if(ok)ok=c.state==SP_READY && (ULONG_PTR)c.move==e->allocation+(reference==3 ? MODULE_MOVE_PRESENTATION_SWEEP:reference==2 ? MODULE_MOVE_PRESENTATION_REFERENCE:reference ? MODULE_MOVE_REFERENCE:MODULE_MOVE_CONTINUOUS) &&
        sp_field(e,offsetof(SpawnCommand,pending_engine),&(EngineFrame){.rpm=4321,.running=1,.at=12345},sizeof(EngineFrame)) &&
        sp_field(e,offsetof(SpawnCommand,pose_state),&pending,4) && fx_module_pulse(e,&c) && c.pose_applied==1 &&
        c.playback_engine.rpm==4321 && c.playback_engine.running==1 && c.playback_engine.at==12345 &&
        fx_moves==moves && fx_position_calls==positions+1 && fx_orientation_calls==orientations+1 && !fx_bad && !memcmp(fx_info,source,sizeof(source));
    if(ok && reference)ok=fx_source_addrefs==source_adds+1 && fx_source_releases==source_releases+1 &&
        *(float *)(fx_physics+0x40)==104 && *(float *)(fx_physics+0x44)==200 && *(float *)(fx_physics+0x48)==312 && *(float *)(reference_body+0x40)==100;
    if(ok && reference==2) {
        ok=fx_presentation_calls==presentation_calls+10 && fx_presentation_steer==.25f && fx_presentation_rpm==300 &&
           !memcmp(reference_before,reference_body,sizeof(reference_body));
        for(unsigned i=0;ok && i<4;i++)ok=fx_presentation_phase[i]==(float)i-.5f && fx_presentation_speed[i]==(float)i*5;
    }
    if(ok && reference>=3) {
        ok=fx_presentation_calls==presentation_calls+10 && fx_presentation_steer>=-.301f && fx_presentation_steer<=.301f &&
           fx_presentation_rpm>=104.7f && fx_presentation_rpm<=628.4f && !memcmp(reference_before,reference_body,sizeof(reference_body));
        for(unsigned i=0;ok && i<4;i++)ok=fx_presentation_phase[i]>=-3.142f && fx_presentation_phase[i]<=3.142f && fx_presentation_speed[i]==3.14159265359f;
    }
    if(ok && reference>=2) {
        /* Invalid source data must cancel before ANY proxy setter, with a
         * balanced source reference and the ordinary unload lifecycle. */
        uint32_t nan=0x7fc00000;memcpy(reference_body+0x570+0x253c,&nan,4);
        ok=fx_module_pulse(e,&c) && c.cancel && c.state==SP_UNLOADING &&
           fx_source_addrefs==source_adds+2 && fx_source_releases==source_releases+2;
        memcpy(reference_body+0x570+0x253c,reference_before+0x570+0x253c,4);
        ok=ok && !memcmp(reference_before,reference_body,sizeof(reference_body));
        puts(ok ? "MODULE_FIXTURE_PRESENTATION_INVALID_SOURCE_CANCELS=PASS":"MODULE_FIXTURE_PRESENTATION_INVALID_SOURCE_CANCELS=FAIL");
    } else if(ok)ok=sp_field(e,offsetof(SpawnCommand,cancel),&cancel,4) && fx_module_pulse(e,&c);
    if(ok)ok=c.state==SP_UNLOADING &&
        fx_moves==moves && fx_position_calls==positions+1 && fx_orientation_calls==orientations+1 &&
        (reference<2 || fx_presentation_calls==presentation_calls+10);
    if(ok) {
        void *unload=c.unload_request;
        ok=sp_request_remove(e) && fx_module_pulse(e,&c) &&
           c.state==SP_UNLOADING && c.unload_request==unload && !c.car;
        puts(ok ? "MODULE_FIXTURE_HOST_REMOVE_DURING_NATIVE_UNLOAD_PRESERVES_REQUEST=PASS":
                  "MODULE_FIXTURE_HOST_REMOVE_DURING_NATIVE_UNLOAD_PRESERVES_REQUEST=FAIL");
    }
    fx_weak_complete=TRUE;
    if(ok)ok=fx_module_pulse(e,&c) && c.state==SP_REMOVED && !c.car;
    fx_sim[0xd0/8]=old_vector;memcpy(fx_owner+0x7740,&old_physics,8);
    const char *name=reference==3 ? "MODULE_FIXTURE_PRESENTATION_SWEEP_PROXY_ONLY_SOURCE_UNCHANGED":reference==2 ? "MODULE_FIXTURE_PRESENTATION_REFERENCE_NATIVE_ABI_PROXY_ONLY_SOURCE_UNCHANGED":reference ? "MODULE_FIXTURE_LOCAL_REFERENCE_SOURCE_RETAIN_READ_RELEASE_PROXY_ONLY":"MODULE_FIXTURE_CONTINUOUS_SETTERS_PROXY_ONLY_CANCEL_AND_UNLOAD";
    printf("%s=%s\n",name,ok ? "PASS":"FAIL");return ok;
}

static unsigned fx_join_moves;
static ULONG_PTR fx_map_root[32],fx_map_control[4],fx_map_control_vt[2],fx_map_item_vt[2];
static unsigned fx_map_adds,fx_map_removes,fx_map_deletes,fx_map_vehicle_tags,fx_map_world_tags,fx_map_moves;
static void SPAWN_ABI fx_map_control_delete(void *p) { (void)p;fx_bad=TRUE; }
static NativeMapRef *SPAWN_ABI fx_map_lookup(NativeMapRef *out,const NativeMapString *name)
{
    if(strcmp(name->text,"default") || name->length!=7 || name->capacity!=15)fx_bad=TRUE;
    InterlockedIncrement((LONG *)((BYTE *)fx_map_control+8));
    *out=(NativeMapRef){fx_map_root,fx_map_control};return out;
}
static void *SPAWN_ABI fx_map_construct(void *p) { *(ULONG_PTR *)p=(ULONG_PTR)fx_map_item_vt;return p; }
static const char *SPAWN_ABI fx_map_intern(const char *p) { return p; }
static void SPAWN_ABI fx_map_tag(void *p,const char *key,const char *value)
{
    (void)p;
    if(!strcmp(key,"type")) {
        if(!strcmp(value,"vehicle"))++fx_map_vehicle_tags;
        else if(!strcmp(value,"vehicle_out_of_universe"))++fx_map_world_tags;
        else fx_bad=TRUE;
    }
    if(!strcmp(key,"car_controller_state") && strcmp(value,"human"))fx_bad=TRUE;
}
static void SPAWN_ABI fx_map_geometry(void *p,const float *position,const float *offset,float angle)
{
    if(!isfinite(angle) || fabsf(angle)>3.142f || offset[0] || offset[1] || offset[2] ||
       memcmp(position,fx_physics+0x40,12))fx_bad=TRUE;
    *(uint32_t *)((BYTE *)p+0x50)=2;++fx_map_moves;
}
static void SPAWN_ABI fx_map_add(void *root,void *p)
{
    if(root!=fx_map_root || *(uint32_t *)((BYTE *)p+0x20) || *(uint32_t *)((BYTE *)p+0x50)!=2)fx_bad=TRUE;
    ++*(uint32_t *)((BYTE *)p+0x20);++fx_map_adds;
}
static void SPAWN_ABI fx_map_remove(void *root,void *p)
{
    if(root!=fx_map_root || *(uint32_t *)((BYTE *)p+0x20)!=1)fx_bad=TRUE;
    --*(uint32_t *)((BYTE *)p+0x20);++fx_map_removes;
}
static void *SPAWN_ABI fx_map_delete(void *p,unsigned flags)
{
    if(flags!=1 || *(uint32_t *)((BYTE *)p+0x20))fx_bad=TRUE;
    HeapFree(GetProcessHeap(),0,p);++fx_map_deletes;return 0;
}
static void *SPAWN_ABI fx_map_allocate(uint64_t size) { return HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,(SIZE_T)size); }
static BOOL fx_map_module(Experiment *e,SpawnCommand *c)
{
    fx_map_control_vt[0]=fx_map_control_vt[1]=(ULONG_PTR)fx_map_control_delete;
    fx_map_control[0]=(ULONG_PTR)fx_map_control_vt;((LONG *)fx_map_control)[2]=((LONG *)fx_map_control)[3]=1;
    fx_map_root[0]=(ULONG_PTR)fx_map_item_vt;
    fx_map_adds=fx_map_removes=fx_map_deletes=fx_map_vehicle_tags=fx_map_world_tags=fx_map_moves=0;
    RemoteModelApi api={.map={.enabled=1,.root_vtable=fx_map_root[0],.control_vtable=fx_map_control[0],
        .item_vtable=(ULONG_PTR)fx_map_item_vt,.allocate=fx_map_allocate,.lookup=fx_map_lookup,.construct=fx_map_construct,
        .intern=fx_map_intern,.tag=fx_map_tag,.geometry=fx_map_geometry,.add=fx_map_add,.remove=fx_map_remove,.destroy=fx_map_delete}};
    ULONG_PTR previous_api=(ULONG_PTR)c->remote_api,address=e->allocation+7000;uint32_t previous_id=c->requested_car_id,id=1;
    BYTE saved[64];memcpy(saved,fx_physics+0x40,16);memcpy(saved+16,fx_physics+0x80,48);
    const float basis[12]={1,0,0,0,0,1,0,0,0,0,1,0};float position[4];memcpy(position,c->target,16);
    memcpy(fx_physics+0x40,position,16);memcpy(fx_physics+0x80,basis,48);
    BOOL ok=write_exact(e->process,address,&api,sizeof(api)) &&
        sp_field(e,offsetof(SpawnCommand,remote_api),&address,8) &&
        sp_field(e,offsetof(SpawnCommand,requested_car_id),&id,4) && fx_module_pulse(e,c) &&
        read_exact(e->process,address,&api,sizeof(api)) && api.map_state.registered && api.map_world_state.registered &&
        api.map_state.updates==1 && api.map_world_state.updates==1 && fx_map_adds==2 &&
        fx_map_vehicle_tags==1 && fx_map_world_tags==1 && ((LONG *)fx_map_control)[2]==3 && !fx_bad;
    if(!ok)printf("MAP_FIXTURE_CREATE_DEBUG state=%u car=0x%llx api=0x%llx registered=%u/%u errors=%u/%u updates=%llu/%llu adds=%u tags=%u/%u refs=%ld bad=%u\n",
        c->state,(ULONGLONG)c->car,(ULONGLONG)c->remote_api,api.map_state.registered,api.map_world_state.registered,
        api.map_state.error,api.map_world_state.error,api.map_state.updates,api.map_world_state.updates,
        fx_map_adds,fx_map_vehicle_tags,fx_map_world_tags,((LONG *)fx_map_control)[2],fx_bad);
    *(float *)(fx_physics+0x40)+=.1f;
    if(ok)ok=fx_module_pulse(e,c) && fx_map_moves==4 && fx_map_adds==2 && !fx_bad;
    if(!ok)printf("MAP_FIXTURE_FOLLOW_DEBUG moves=%u adds=%u bad=%u\n",fx_map_moves,fx_map_adds,fx_bad);
    uint32_t stop=1;
    if(ok)ok=write_exact(e->process,address+offsetof(RemoteModelApi,map)+offsetof(NativeMapApi,stop),&stop,4) &&
        fx_module_pulse(e,c) && module_map_stop(e) && fx_map_removes==2 && fx_map_deletes==2 && ((LONG *)fx_map_control)[2]==1 && !fx_bad;
    memcpy(fx_physics+0x40,saved,16);memcpy(fx_physics+0x80,saved+16,48);
    BOOL restored=sp_field(e,offsetof(SpawnCommand,remote_api),&previous_api,8) &&
        sp_field(e,offsetof(SpawnCommand,requested_car_id),&previous_id,4);
    puts(ok && restored ? "MODULE_FIXTURE_NATIVE_MAP_BOTH_PROFILES_FOLLOW_STOP_ACK_REMOVE_SHARED_REFS=PASS":"MODULE_FIXTURE_NATIVE_MAP_BOTH_PROFILES_FOLLOW_STOP_ACK_REMOVE_SHARED_REFS=FAIL");
    return ok && restored;
}
static void SPAWN_ABI fx_join_move(void *owner,const float *position,const float *basis)
{
    if(owner!=fx_owner || fx_source_addrefs<=fx_source_releases || position[0]!=101 || position[1]!=202 ||
       position[2]!=303 || basis[0]!=1 || basis[5]!=1 || basis[10]!=1)fx_bad=TRUE;
    ++fx_join_moves;
}
static BOOL fx_join_module(Experiment *e,SpawnCommand *c)
{
    ULONG_PTR old_vector=fx_sim[0xd0/8],info=(ULONG_PTR)fx_info,physics=(ULONG_PTR)fx_physics+0x570;
    ULONG_PTR old_physics=0,old_alias=0;memcpy(&old_physics,fx_owner+0x7740,8);memcpy(&old_alias,fx_owner+0x2d8,8);
    unsigned char old_active=fx_owner[0x9361];fx_owner[0x9361]=1;
    memcpy(fx_owner+0x7740,&physics,8);memcpy(fx_owner+0x2d8,&info,8);
    fx_source_entries[0]=(ULONG_PTR)fx_owner;fx_source_vector[0]=(ULONG_PTR)fx_source_entries;
    fx_source_vector[1]=fx_source_vector[2]=(ULONG_PTR)(fx_source_entries+1);fx_sim[0xd0/8]=(ULONG_PTR)fx_source_vector;
    NativeJoinSpawn join={.state=1,.owner=(ULONG_PTR)fx_owner,.physics=physics,.info=info,.generation=*(uint32_t *)(fx_info+0x308),
        .apply=fx_join_move,.position={101,202,303,0},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    unsigned moves=fx_join_moves,adds=fx_source_addrefs,releases=fx_source_releases;
    BOOL ok=sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) && fx_module_pulse(e,c) &&
        c->join_spawn.state==3 && !c->join_spawn.error && fx_join_moves==moves+1 &&
        fx_source_addrefs==adds+1 && fx_source_releases==releases+1 && !fx_bad;
    ok=ok && fx_module_pulse(e,c) && fx_join_moves==moves+1;
    ++join.generation;
    ok=ok && sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) && fx_module_pulse(e,c) && c->join_spawn.state==4 && fx_join_moves==moves+1;
    --join.generation;join.position[0]=NAN;
    ok=ok && sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) && fx_module_pulse(e,c) && c->join_spawn.state==4 && fx_join_moves==moves+1;
    join.position[0]=101;fx_source_vector[1]=fx_source_vector[0];
    ok=ok && sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) && fx_module_pulse(e,c) && c->join_spawn.state==4 && fx_join_moves==moves+1;
    fx_source_vector[1]=fx_source_vector[2];join.owner=(ULONG_PTR)fx_car;
    ok=ok && sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) && fx_module_pulse(e,c) && c->join_spawn.state==4 && fx_join_moves==moves+1;
    fx_sim[0xd0/8]=old_vector;memcpy(fx_owner+0x7740,&old_physics,8);memcpy(fx_owner+0x2d8,&old_alias,8);fx_owner[0x9361]=old_active;
    puts(ok ? "MODULE_FIXTURE_JOIN_SPAWN_ONCE_RETAIN_GENERATION_NAN_MEMBERSHIP_PROXY_REFUSAL=PASS":"MODULE_FIXTURE_JOIN_SPAWN_ONCE_RETAIN_GENERATION_NAN_MEMBERSHIP_PROXY_REFUSAL=FAIL");return ok;
}
static int sp_module_fixture(void)
{
    if(sp_fixture())return 1;
    float phase,steer,rpm;
    presentation_sweep(0,1000,&phase,&steer,&rpm);
    BOOL sweep=fabsf(phase+3.14159265f)<.0001f && fabsf(steer+.3f)<.0001f && fabsf(rpm-104.719755f)<.0001f;
    presentation_sweep(4000,1000,&phase,&steer,&rpm);
    sweep=sweep && fabsf(steer-.3f)<.0001f && fabsf(rpm-628.31853f)<.0001f;
    presentation_sweep(1000,1000,&phase,&steer,&rpm);sweep=sweep && fabsf(phase)<.0001f;
    presentation_sweep(8000,1000,&phase,&steer,&rpm);sweep=sweep && fabsf(steer+.3f)<.0001f && fabsf(rpm-104.719755f)<.0001f;
    puts(sweep ? "MODULE_FIXTURE_PRESENTATION_SWEEP_TIMING_AND_LIMITS=PASS":"MODULE_FIXTURE_PRESENTATION_SWEEP_TIMING_AND_LIMITS=FAIL");
    if(!sweep)return 1;
    sp_module_route=TRUE;fx_module_calls=0;
    fx_module_vt[7]=(ULONG_PTR)fx_module_post;
    SpawnCommand initial=fx_expected;
    initial.remote_motion=initial.smooth_motion=initial.window_coast=0;
    initial.select_traffic_source=0;initial.deadline=UINT64_MAX;
    initial.state=SP_IDLE;initial.cancel=0;
    BYTE *site=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!site)return 1;memcpy(site,spawn_original,5);
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),.site=(ULONG_PTR)site};
    SpawnCommand c={0};unsigned factories=fx_factories,adds=fx_addrefs,releases=fx_releases;
    BOOL ok=sp_allocate(&e,&initial) && sp_patch(&e,TRUE,NULL) &&
        fx_module_pulse(&e,&c) && c.state==SP_IDLE && c.ticks==1 && fx_module_calls==1 &&
        fx_factories==factories && !fx_bad && equal_memory(e.process,e.site,spawn_original,5);
    puts(ok ? "MODULE_FIXTURE_PASSTHROUGH_RECEIVER_FLOAT_RETURN_AND_OBSERVER=PASS":"MODULE_FIXTURE_PASSTHROUGH_RECEIVER_FLOAT_RETURN_AND_OBSERVER=FAIL");
    if(ok)ok=fx_independent_world_route(&e,&initial);
    if(ok)ok=sp_state(&e,SP_CREATE);
    for(unsigned i=0;ok && i<7;i++)ok=fx_module_pulse(&e,&c);
    ok=ok && c.state==SP_READY && c.activation_calls==1 && c.placement_calls==1 &&
        fx_factories==factories+1 && fx_addrefs==adds+1 && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_CREATE_PLACE_ACTIVATE=PASS":"MODULE_FIXTURE_CREATE_PLACE_ACTIVATE=FAIL");
    if(ok)ok=fx_join_module(&e,&c);
    if(ok)ok=fx_map_module(&e,&c);
    if(ok)ok=sp_state(&e,SP_REMOVE) && fx_module_pulse(&e,&c) && c.state==SP_UNLOADING;
    fx_weak_complete=TRUE;
    if(ok)ok=fx_module_pulse(&e,&c) && c.state==SP_REMOVED && !c.car && !c.request && !c.unload_request &&
        fx_releases==releases+1 && !fx_bad;
    puts(ok ? "MODULE_FIXTURE_NATIVE_UNLOAD=PASS":"MODULE_FIXTURE_NATIVE_UNLOAD=FAIL");
    IntegrityGuard guard={0};BOOL cleaned=sp_cleanup(&e,&guard);
    if(ok && cleaned) {
        ok=fx_remote_models(&e,&initial);
        cleaned=sp_cleanup(&e,&guard);
    }
    if(ok && cleaned) { ok=fx_continuous_module(&e,&initial,FALSE);cleaned=sp_cleanup(&e,&guard); }
    if(ok && cleaned) { ok=fx_continuous_module(&e,&initial,TRUE);cleaned=sp_cleanup(&e,&guard); }
    if(ok && cleaned) { ok=fx_continuous_module(&e,&initial,2);cleaned=sp_cleanup(&e,&guard); }
    if(ok && cleaned) { ok=fx_continuous_module(&e,&initial,3);cleaned=sp_cleanup(&e,&guard); }
    if(ok && cleaned) { ok=fx_custom_import(&e,&initial);cleaned=sp_cleanup(&e,&guard); }
    BOOL original=fx_module[0]==(ULONG_PTR)fx_module_vt && !module_route.spec_allocation;
    printf("MODULE_FIXTURE=%s restored=%s allocation_released=%s\n",ok && cleaned && original ? "PASS":"FAIL",original ? "yes":"NO",e.allocation ? "NO":"yes");
    VirtualFree(site,0,MEM_RELEASE);sp_module_route=FALSE;
    return ok && cleaned && original ? 0:1;
}

