/* Optional engine-owned PostPhysicsUpdate route. No game code or CRC slot is
 * changed. The original per-instance vtable is restored before releasing data. */
typedef struct {
    ULONG_PTR owner,original,clone,callback,app_site,spec_allocation;
    unsigned callback_slot;
    BOOL capture_final_join,final_join_captured;
    NativeJoinSpawn final_join; /* Host-only snapshot, captured after native drain. */
} ModuleRoute;
static ModuleRoute module_route={.callback_slot=7};
static ModuleRoute *module_route_for(Experiment *e)
{ return e->module_route_context ? (ModuleRoute *)e->module_route_context:&module_route; }
static BOOL module_pause(Experiment *e,Paused *threads,unsigned *count,BOOL scan_stack)
{
    if(!pause_all(e,threads,count))return FALSE;
    BOOL ok=TRUE;
    for(unsigned i=0;ok && i<*count;i++) {
        CONTEXT c={0};c.ContextFlags=CONTEXT_FULL;
        if(!GetThreadContext(threads[i].handle,&c)) { ok=FALSE;break; }
        if(c.Rip>=e->allocation && c.Rip<e->allocation+32768) { ok=FALSE;break; }
        ULONG_PTR registers[]={c.Rax,c.Rbx,c.Rcx,c.Rdx,c.Rsi,c.Rdi,c.Rbp,c.R8,c.R9,c.R10,c.R11,c.R12,c.R13,c.R14,c.R15};
        for(unsigned j=0;j<sizeof(registers)/sizeof(registers[0]);j++)
            if(registers[j]>=e->allocation && registers[j]<e->allocation+32768)ok=FALSE;
        if(scan_stack) {
            /* Stop scanning at the mapped stack allocation boundary. Refuse
             * stale callback/table pointers rather than freeing beneath them. */
            MEMORY_BASIC_INFORMATION region;
            if(VirtualQueryEx(e->process,(void *)c.Rsp,&region,sizeof(region))!=sizeof(region)) { ok=FALSE;break; }
            ULONG_PTR end=(ULONG_PTR)region.BaseAddress+region.RegionSize;
            if(end<c.Rsp || end-c.Rsp>8*1024*1024) { ok=FALSE;break; }
            ULONG_PTR at=c.Rsp;
            while(ok && at+8<=end) {
                ULONG_PTR values[128];SIZE_T bytes=end-at;if(bytes>sizeof(values))bytes=sizeof(values);bytes-=bytes%8;
                if(!read_exact(e->process,at,values,bytes)) { ok=FALSE;break; }
                for(unsigned j=0;j<bytes/8;j++)if(values[j]>=e->allocation && values[j]<e->allocation+32768) { ok=FALSE;break; }
                at+=bytes;
            }
        }
    }
    if(!ok) { resume_all(threads,*count);*count=0; }
    return ok;
}
static BOOL module_patch(Experiment *e,BOOL install,const Player *player)
{
    ModuleRoute *route=module_route_for(e);
    Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS);unsigned count=0;
    if(!threads)return FALSE;
    if(!module_pause(e,threads,&count,FALSE)) { HeapFree(GetProcessHeap(),0,threads);return FALSE; }
    ULONG_PTR expected=install ? route->original:route->clone;
    ULONG_PTR desired=install ? route->clone:route->original;
    BOOL ok=equal_memory(e->process,route->owner,&expected,8);
    if(ok && player)ok=same_player(e->process,player);
    BOOL attempted=ok;
    if(ok)ok=write_exact(e->process,route->owner,&desired,8) && equal_memory(e->process,route->owner,&desired,8);
    if(ok)e->installed=install;
    else if(attempted && !equal_memory(e->process,route->owner,&expected,8)) {
        BOOL rollback=write_exact(e->process,route->owner,&expected,8) && equal_memory(e->process,route->owner,&expected,8);
        if(!rollback)e->installed=TRUE; /* retain callback ownership on uncertainty */
    }
    BOOL resumed=resume_all(threads,count);HeapFree(GetProcessHeap(),0,threads);return ok && resumed;
}
static BOOL module_allocate(Experiment *e,const SpawnCommand *c)
{
    ModuleRoute *route=module_route_for(e);
    if(route->callback_slot>=64)return FALSE;
    route->owner=c->car_module;route->original=c->car_module_vt;route->app_site=e->site;
    ULONG_PTR table[65];
    if(!equal_memory(e->process,route->owner,&route->original,8) ||
       !read_exact(e->process,route->original-8,table,sizeof(table)))return FALSE;
    route->callback=table[1+route->callback_slot];
    e->allocation=(ULONG_PTR)VirtualAllocEx(e->process,NULL,32768,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!e->allocation)return FALSE;
    route->clone=e->allocation+6144+8;
    table[1+route->callback_slot]=e->allocation;
    SpawnCommand command=*c;command.car_module_vt=route->clone;
    if((ULONG_PTR)c->move==1)command.move=(SpMove)(e->allocation+MODULE_MOVE_CONTINUOUS);
    if((ULONG_PTR)c->move==2)command.move=(SpMove)(e->allocation+MODULE_MOVE_REFERENCE);
    if((ULONG_PTR)c->move==3)command.move=(SpMove)(e->allocation+MODULE_MOVE_PRESENTATION_REFERENCE);
    if((ULONG_PTR)c->move==4)command.move=(SpMove)(e->allocation+MODULE_MOVE_PRESENTATION_SWEEP);
    if(c->requested_car_id) {
        if(!c->remote_api)return FALSE;
        command.remote_api=(void *)(e->allocation+7000);
        command.prepare_remote=(SpPrepare)(e->allocation+MODULE_PREPARE_REMOTE);
    }
    if(c->remote_spec && c->remote_spec_bytes) {
        if(!car_spec_valid(c->remote_spec,c->remote_spec_bytes))return FALSE;
        route->spec_allocation=(ULONG_PTR)VirtualAllocEx(e->process,NULL,c->remote_spec_bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!route->spec_allocation || !write_exact(e->process,route->spec_allocation,c->remote_spec,c->remote_spec_bytes))return FALSE;
        command.remote_spec=(const unsigned char *)route->spec_allocation;
    }
    static BYTE bytes[sizeof(module_hook_bytes)];memcpy(bytes,module_hook_bytes,sizeof(bytes));
    memcpy(bytes+MODULE_RESUME,&route->callback,8);memcpy(bytes+MODULE_CONTEXT,&command,sizeof(command));
    DWORD old;
    BOOL ok=write_exact(e->process,e->allocation,bytes,sizeof(bytes)) &&
        (!c->requested_car_id || write_exact(e->process,e->allocation+7000,c->remote_api,sizeof(RemoteModelApi))) &&
        write_exact(e->process,e->allocation+6144,table,sizeof(table)) &&
        VirtualProtectEx(e->process,(void *)e->allocation,4096,PAGE_EXECUTE_READ,&old) &&
        VirtualProtectEx(e->process,(void *)(e->allocation+8192),20480,PAGE_EXECUTE_READ,&old) &&
        FlushInstructionCache(e->process,(void *)e->allocation,32768);
    if(ok && sp_native_audio) {
        AudioLiveState audio={.enabled=1,.api=sp_audio_api};
        ok=write_exact(e->process,e->allocation+MODULE_AUDIO_CONTROL,&audio,sizeof(audio));
    }
    return ok;
}
static BOOL module_map_stop(Experiment *e)
{
    SpawnCommand command;
    if(!read_exact(e->process,e->allocation+MODULE_CONTEXT,&command,sizeof(command)))return FALSE;
    if(!command.requested_car_id || !command.remote_api)return TRUE;
    ULONG_PTR address=e->allocation+7000;
    NativeMapApi api;NativeMapState state,world;
    if(!read_exact(e->process,address+offsetof(RemoteModelApi,map),&api,sizeof(api)))return FALSE;
    if(!api.enabled)return TRUE;
    if(!e->installed) {
        return read_exact(e->process,address+offsetof(RemoteModelApi,map_state),&state,sizeof(state)) &&
            read_exact(e->process,address+offsetof(RemoteModelApi,map_world_state),&world,sizeof(world)) &&
            !state.item && !state.root.control && !state.registered && !world.item && !world.root.control && !world.registered;
    }
    uint32_t stop=1;
    if(!write_exact(e->process,address+offsetof(RemoteModelApi,map)+offsetof(NativeMapApi,stop),&stop,4))return FALSE;
    ULONGLONG report=GetTickCount64()+15000;
    for(;;) {
        if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)return FALSE;
        if(!read_exact(e->process,address+offsetof(RemoteModelApi,map_state),&state,sizeof(state)))return FALSE;
        if(!read_exact(e->process,address+offsetof(RemoteModelApi,map_world_state),&world,sizeof(world)))return FALSE;
        if(state.stopped && !state.item && !state.root.control && !state.registered &&
           world.stopped && !world.item && !world.root.control && !world.registered) {
            printf("NATIVE_MAP_CLEANUP updates=%llu error=%u world_updates=%llu world_error=%u detached=yes context_released=yes\n",state.updates,state.error,world.updates,world.error);
            return TRUE;
        }
        if(GetTickCount64()>report) {
            puts("NATIVE_MAP_CLEANUP_PENDING retaining_callback_mapping=yes");fflush(NULL);report=GetTickCount64()+15000;
        }
        Sleep(20);
    }
}
static BOOL module_skid_stop(Experiment *e)
{
    SpawnCommand command;
    if(!read_exact(e->process,e->allocation+MODULE_CONTEXT,&command,sizeof(command)))return FALSE;
    if(!command.requested_car_id || !command.remote_api)return TRUE;
    ULONG_PTR address=e->allocation+7000+offsetof(RemoteModelApi,skid);SkidNative s;
    if(!read_exact(e->process,address,&s,sizeof(s)))return FALSE;
    if(!s.enabled)return TRUE;
    if(!e->installed)return !s.owned;
    uint32_t stop=1;
    if(!write_exact(e->process,address+offsetof(SkidNative,stop),&stop,4))return FALSE;
    ULONGLONG report=GetTickCount64()+15000;
    for(;;) {
        if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)return FALSE;
        if(!read_exact(e->process,address,&s,sizeof(s)))return FALSE;
        if(!s.owned && s.pending!=2) {
            printf("NATIVE_SKID_CLEANUP submitted=%llu stopped=%llu error=%u registration_released=yes\n",s.submitted,s.stopped,s.error);fflush(NULL);return TRUE;
        }
        if(GetTickCount64()>report) { puts("NATIVE_SKID_CLEANUP_PENDING resume_if_paused=yes retaining_mapping=yes");fflush(NULL);report=GetTickCount64()+15000; }
        Sleep(20);
    }
}
static BOOL module_world_stop(Experiment *e)
{
    WorldNativeState state;
    if(!read_exact(e->process,e->allocation+MODULE_WORLD_CONTROL,&state,sizeof(state)))return FALSE;
    if(!state.enabled)return TRUE;
    uint32_t stop=1;
    if(!write_exact(e->process,e->allocation+MODULE_WORLD_CONTROL+offsetof(WorldNativeState,stop),&stop,4))return FALSE;
    ULONGLONG report=GetTickCount64()+10000;
    for(;;) {
        if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)return FALSE;
        if(!read_exact(e->process,e->allocation+MODULE_WORLD_CONTROL,&state,sizeof(state)))return FALSE;
        if(!state.gate.owned && !state.actual_flags && (!state.trainer.enabled || state.trainer.stopped || (!state.trainer.clock_owned && !state.trainer.weather_owned))) {
            printf("WORLD_NATIVE_CLEANUP blockers_removed=yes updates=%llu\n",state.gate.updates);fflush(NULL);return TRUE;
        }
        if(GetTickCount64()>report) { puts("WORLD_NATIVE_CLEANUP_PENDING resume_if_paused=yes retaining_mapping=yes");fflush(NULL);report=GetTickCount64()+10000; }
        Sleep(20);
    }
}
static BOOL module_audio_stop(Experiment *e)
{
    AudioLiveState audio;
    if(!read_exact(e->process,e->allocation+MODULE_AUDIO_CONTROL,&audio,sizeof(audio)))return FALSE;
    if(!audio.enabled)return TRUE;
    uint32_t stop=1;
    if(!write_exact(e->process,e->allocation+MODULE_AUDIO_CONTROL+offsetof(AudioLiveState,stop),&stop,4))return FALSE;
    ULONGLONG report=GetTickCount64()+15000;
    for(;;) {
        if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)return FALSE;
        if(!read_exact(e->process,e->allocation+MODULE_AUDIO_CONTROL,&audio,sizeof(audio)))return FALSE;
        uint32_t module_active=1;
        BOOL idle=FALSE;
        if(!audio.safe_to_unhook && read_exact(e->process,e->allocation+MODULE_ACTIVE,&module_active,4))
            idle=audio_live_unstarted_after_stop(&audio,module_active);
        if(audio.safe_to_unhook || idle) {
            if(idle)puts("NATIVE_AUDIO_IDLE_CLEANUP never_initialized=yes module_inactive=yes stop_published=yes external_unhook_guards=required");
            printf("NATIVE_AUDIO_ATTACHMENT reason=%u completion_status=%u result_mask=%u interface_vtable=0x%llx occupied_offset=0x%x\n",
                audio.callback.refused_reason,audio.callback.completion_status,audio.callback.result_mask,
                audio.callback.result_interface_vtable,audio.callback.occupied_offset);
            printf("NATIVE_AUDIO_RESULT attached=%s updates=%llu error=%u callbacks=%u active=%u quiescent=yes\n",
                audio.updates ? "yes":"no",audio.updates,audio.error,audio.callback.bridge.callback_leases,audio.callback.bridge.active_calls);fflush(NULL);
            return !audio.callback.bridge.callback_leases && !audio.callback.bridge.active_calls;
        }
        if(GetTickCount64()>report) {
            puts("NATIVE_AUDIO_CLEANUP_PENDING retaining_callback_mapping=yes");fflush(NULL);report=GetTickCount64()+15000;
        }
        Sleep(20);
    }
}
static BOOL module_release(Experiment *e)
{
    ModuleRoute *route=module_route_for(e);
    /* Allow already-loaded call targets to complete after vptr restoration. */
    Sleep(100);
    Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS);if(!threads)return FALSE;
    ULONGLONG until=GetTickCount64()+10000;BOOL ok=FALSE;
    while(GetTickCount64()<until) {
        unsigned count=0;
        if(module_pause(e,threads,&count,TRUE)) {
            uint32_t active=1;
            ok=read_exact(e->process,e->allocation+MODULE_ACTIVE,&active,4) && !active &&
                equal_memory(e->process,route->owner,&route->original,8);
            if(ok && route->capture_final_join && !route->final_join_captured) {
                ok=read_exact(e->process,e->allocation+MODULE_CONTEXT+offsetof(SpawnCommand,join_spawn),
                    &route->final_join,sizeof(route->final_join));
                if(ok)route->final_join_captured=TRUE;
            }
            if(ok && route->spec_allocation) {
                ok=VirtualFreeEx(e->process,(void *)route->spec_allocation,0,MEM_RELEASE);
                if(ok)route->spec_allocation=0;
            }
            ok=ok && VirtualFreeEx(e->process,(void *)e->allocation,0,MEM_RELEASE);
            BOOL resumed=resume_all(threads,count);ok=ok && resumed;break;
        }
        Sleep(10);
    }
    HeapFree(GetProcessHeap(),0,threads);
    if(ok)e->allocation=0;
    else { puts("MODULE_ROUTE_RELEASE_PENDING: callback mapping retained; no live resources freed.");fflush(NULL); }
    return ok;
}
