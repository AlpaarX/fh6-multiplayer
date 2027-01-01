#pragma once
/* A separate route on the game's spawning service allows AI policy to remain
 * active while the ordinary CarModule route creates/removes a remote player. */
static struct {
    Experiment experiment;
    ModuleRoute route;
    IntegrityGuard guard;
    uint64_t frequency;
    ULONG_PTR base;
    uint32_t desired;
    ULONGLONG published,applied_at;
} world_client;

static BOOL world_native_profile(HANDLE process,ULONG_PTR base,WorldNativeState *s)
{
    ULONG_PTR root,table,slots,owner=0,population=0;
    if(!read_pointer(process,base+0xa882a18,&root) || !read_pointer(process,root+8,&table) ||
       !read_pointer(process,table+0xe8,&slots))return FALSE;
    for(unsigned i=0;i<1024;i++) {
        ULONG_PTR candidate=0,vt=0;
        if(!read_exact(process,slots+i*16,&candidate,8))return FALSE;
        if(!candidate || !read_exact(process,candidate,&vt,8))continue;
        if(vt==base+0x6a5d010) { if(owner)return FALSE;owner=candidate; }
        if(vt==base+0x6a5cd58) { if(population)return FALSE;population=candidate; }
    }
    static const BYTE insert[]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0xd9};
    static const BYTE erase[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9};
    static const BYTE traffic[]={0x48,0x8b,0x89,0x40,1,0,0,0x48,0x8b,1,0x48,0xff,0x60,0x28};
    static const BYTE festival[]={0x48,0x89,0x5c,0x24,8,0x48,0x89,0x6c,0x24,0x10};
    ULONG_PTR callback=base+0x2174fb0;
    if(!owner || !population || !equal_memory(process,base+0x6a5d010+0xa8,&callback,8) ||
       !equal_memory(process,base+0x3e6d190,insert,sizeof(insert)) ||
       !equal_memory(process,base+0x3e6e5c0,erase,sizeof(erase)) ||
       !equal_memory(process,base+0x2174f10,traffic,sizeof(traffic)) ||
       !equal_memory(process,base+0x2174d20,festival,sizeof(festival)))return FALSE;
    *s=(WorldNativeState){.enabled=1,.requested=1};
    WorldSpawnGateApi *a=&s->gate.api;
    a->owner=(void *)owner;a->owner_vtable=base+0x6a5d010;a->gate_vtable=base+0x6dd7870;
    a->block=(WorldGateChange)(base+0x3e6d190);a->unblock=(WorldGateChange)(base+0x3e6e5c0);
    const char *names[]={"TrafficSpawning","FestivalSpawning"};
    for(unsigned i=0;i<2;i++) {
        ULONG_PTR gate=0,vt=0,text=0;uint64_t length=0,capacity=0,count=0;char name[24]={0};
        if(!read_pointer(process,owner+0x1a0+i*8,&gate) || !read_exact(process,gate,&vt,8) ||
           vt!=a->gate_vtable || !read_exact(process,gate+0x18,&count,8) || count>128 ||
           !read_exact(process,gate+0x58,&length,8) || length!=strlen(names[i]) ||
           !read_exact(process,gate+0x60,&capacity,8))return FALSE;
        text=gate+0x48;
        if(capacity>15 && !read_pointer(process,text,&text))return FALSE;
        if(!read_exact(process,text,name,length+1) || memcmp(name,names[i],length+1))return FALSE;
        a->gates[i]=(void *)gate;
    }
    snprintf(s->gate.key.text,16,"FH6MP_%08lx",(unsigned long)GetCurrentProcessId());
    s->gate.key.length=strlen(s->gate.key.text);s->gate.key.capacity=15;
    WorldAiCleanup *u=&s->cleanup;ULONG_PTR f=0,t=0;
    if(!read_pointer(process,population+0x120,&f) || !read_pointer(process,population+0x128,&t) ||
       !equal_memory(process,f,&(ULONG_PTR){base+0x6501c68},8) ||
       !equal_memory(process,t,&(ULONG_PTR){base+0x6ddf780},8))return FALSE;
    u->owner=(void *)population;u->festival=(void *)f;u->traffic=(void *)t;
    u->owner_vtable=base+0x6a5cd58;u->festival_vtable=base+0x6501c68;u->traffic_vtable=base+0x6ddf780;
    u->clear_traffic=(WorldAiClear)(base+0x2174f10);u->clear_festival=(WorldAiClear)(base+0x2174d20);
    return TRUE;
}

static BOOL world_active_ai(HANDLE process,ULONG_PTR base,unsigned *active)
{
    ULONG_PTR app,manager,simulation,vector,begin,end,capacity;
    *active=0;
    if(!read_pointer(process,base+0xa82a8c0,&app) || !read_pointer(process,app+0x1d0,&manager) ||
       !read_pointer(process,manager+0x20,&simulation) || !read_pointer(process,simulation+0xd0,&vector) ||
       !read_exact(process,vector,&begin,8) || !read_exact(process,vector+8,&end,8) ||
       !read_exact(process,vector+16,&capacity,8) || begin>end || end>capacity || end-begin>65536 || ((end-begin)&7))return FALSE;
    for(ULONG_PTR at=begin;at<end;at+=8) {
        ULONG_PTR car=0,vt=0,info=0;uint32_t kind=0;unsigned char enabled=0;
        if(!read_exact(process,at,&car,8) || !car)continue;
        if(!read_exact(process,car,&vt,8))return FALSE;
        if(vt!=base+0x64a3d38)continue;
        if(!read_pointer(process,car+0x2e0,&info) || !read_exact(process,info+0x6b4,&kind,4) ||
           !read_exact(process,car+0x9361,&enabled,1))return FALSE;
        if(kind>=1 && kind<=3 && enabled)++*active;
    }
    return TRUE;
}

static void world_control_reset(void)
{
    if(world_client.experiment.process)CloseHandle(world_client.experiment.process);
    memset(&world_client,0,sizeof(world_client));
}
static uint32_t world_control_update(HANDLE process,const Player *player,uint32_t flags,uint32_t *actual)
{
    world_solo_spawn_update(process,player);
    *actual=0;
    Experiment *e=&world_client.experiment;
    if(flags&~WORLD_DISABLE_AI)return WORLD_FAILED;
    if(!sp_module_route)return flags ? WORLD_UNSUPPORTED:WORLD_APPLIED;
    if(!e->allocation) {
        if(!flags && !trainer_world_needed())return WORLD_APPLIED;
        if(session_game_paused(process,player->base) && !trainer_world_needed())return WORLD_PENDING;
        WorldNativeState native;
        if(!world_native_profile(process,player->base,&native) || !trainer_world_prepare(process,player,&native))return WORLD_UNSUPPORTED;
        native.requested=flags ? 1:0;
        HANDLE duplicate=0;
        if(!DuplicateHandle(GetCurrentProcess(),process,GetCurrentProcess(),&duplicate,0,FALSE,DUPLICATE_SAME_ACCESS))return WORLD_FAILED;
        world_client.route=(ModuleRoute){.callback_slot=21};
        *e=(Experiment){.process=duplicate,.pid=GetProcessId(duplicate),.site=player->base+0x2a83760,
            .module_route_context=&world_client.route};
        world_client.base=player->base;world_client.frequency=calibrate_tsc();
        ULONG_PTR app=0;
        if(!world_client.frequency || !read_pointer(duplicate,player->base+0xa82a8c0,&app) ||
           !trainer_prepare_world_guard(e,player->base,&world_client.guard)) { world_control_reset();return WORLD_FAILED; }
        SpawnCommand command={.magic=SPAWN_MAGIC,.app=app,.car_module=(uintptr_t)native.gate.api.owner,
            .car_module_vt=player->base+0x6a5d010,.clock_frequency=world_client.frequency,
            .deadline=air_read_tsc()+world_client.frequency*3};
        BOOL ok=module_allocate(e,&command);
        native.gate.api.owner_vtable=world_client.route.clone;
        if(ok)ok=write_exact(e->process,e->allocation+MODULE_WORLD_CONTROL,&native,sizeof(native));
        if(ok)ok=module_patch(e,TRUE,NULL);
        if(!ok) {
            if(!e->allocation || sp_cleanup(e,&world_client.guard))world_control_reset();
            return WORLD_FAILED;
        }
        world_client.desired=flags;world_client.applied_at=GetTickCount64();
        printf("WORLD_NATIVE_ROUTE installed=yes owner=0x%llx callback_slot=21 independent_of_remote_car=yes\n",world_client.route.owner);fflush(NULL);
    }
    if(note_target_exit(e)) { world_control_reset();return WORLD_FAILED; }
    uint32_t requested=flags ? 1:0;
    if(world_client.desired!=flags) {
        if(!write_exact(e->process,e->allocation+MODULE_WORLD_CONTROL+offsetof(WorldNativeState,requested),&requested,4))return WORLD_FAILED;
        world_client.desired=flags;world_client.applied_at=GetTickCount64();
    }
    if(GetTickCount64()-world_client.published>=50) {
        uint64_t deadline=air_read_tsc()+world_client.frequency*3;
        if(!write_exact(e->process,e->allocation+MODULE_CONTEXT+offsetof(SpawnCommand,deadline),&deadline,8))return WORLD_FAILED;
        world_client.published=GetTickCount64();
    }
    WorldNativeState native;
    if(!read_exact(e->process,e->allocation+MODULE_WORLD_CONTROL,&native,sizeof(native)))return WORLD_FAILED;
    trainer_world_publish(e,player,&native);
    *actual=native.actual_flags;
    if(!flags && !native.gate.owned && !native.actual_flags && !trainer_world_needed()) {
        if(!sp_cleanup(e,&world_client.guard))return WORLD_PENDING;
        puts("WORLD_NATIVE_ROUTE restored=yes allocation_released=yes");fflush(NULL);
        world_control_reset();return WORLD_APPLIED;
    }
    if(native.status==WORLD_FAILED)return WORLD_FAILED;
    if(native.status!=WORLD_APPLIED || native.actual_flags!=flags)return WORLD_PENDING;
    if(flags) {
        unsigned active=0;
        if(!world_active_ai(e->process,world_client.base,&active))return WORLD_PENDING;
        if(active) return GetTickCount64()-world_client.applied_at>20000 && !session_game_paused(e->process,world_client.base) ? WORLD_FAILED:WORLD_PENDING;
    }
    return WORLD_APPLIED;
}
static void world_control_close(void)
{
    world_solo_spawn_close();
    Experiment *e=&world_client.experiment;
    if(!e->allocation) { world_control_reset();return; }
    if(note_target_exit(e)) { world_control_reset();return; }
    ULONGLONG report=GetTickCount64()+10000;
    for(;;) {
        if(sp_cleanup(e,&world_client.guard)) { world_control_reset();return; }
        if(note_target_exit(e)) { world_control_reset();return; }
        if(GetTickCount64()>report) { puts("WORLD_DISCONNECT_PENDING retaining_native_mapping=yes");fflush(NULL);report=GetTickCount64()+10000; }
        Sleep(20);
    }
}
