#pragma once
/* Host-side optional audio preflight and checked API resolution. Native callback
 * payload/layout is owned by audio_live; this adapter only reads fingerprints.
 * Requires process helpers, audio entries and sp_audio_api/sp_audio_sweep. */
static BOOL sp_audio_preflight(HANDLE process,ULONG_PTR base)
{
    for(unsigned i=0;i<sizeof(audio_native_entries)/sizeof(audio_native_entries[0]);i++)
        if(!equal_memory(process,base+audio_native_entries[i].rva,audio_native_entries[i].bytes,16))return FALSE;
    const struct { unsigned table,slot,target; } slots[]={
        {0x6c4b5f0,0x208,0x31c6350},{0x6c4b5f0,0x1358,0x31d7920},{0x6c4b5f0,0x928,0x31dc860},{0x6c4b5f0,0x950,0x31dc820},{0x6c4b5f0,0x668,0x31d5f50},{0x6c4b5f0,0x1378,AUDIO_MOTOR_RVA},
        {0x6b6abf0,0x18,0x28ebfa0},{0x6b6abf0,0x48,0x28a3cf0},{0x6b6abf0,0x58,0x28e1390},{0x6b6abf0,0x60,0x28e60b0},
        {0x6b9dce0,0,0x2ad5fb0},{0x6b9dce0,8,0x41ae50},{0x92f3ba0,0,0x725b330}
    };
    for(unsigned i=0;i<sizeof(slots)/sizeof(slots[0]);i++) {
        ULONG_PTR value=base+slots[i].target;
        if(!equal_memory(process,base+slots[i].table+slots[i].slot,&value,8))return FALSE;
    }
    sp_audio_api=(AudioLiveApi){
        .request={.vehicle_vtable=base+0x64a3d38,.physics_vtable=base+0x6c4b5f0,
            .request_control_vtable=base+0x6b9dce0,.event_control_vtable=base+0x6b9dba8,
            .resource_control_vtable=base+0x6b6b270,.allocate=(SpAlloc)(base+0x42e0b0),
            .assign=(AudioStringAssign)(base+0x429840),.destroy_string=(SpDestroy)(base+0x4189f0),
            .construct=(AudioRequestCopy)(base+0x2a9f910)},
        .attachment={.audio_interface_vtable=base+0x6b6abf0,.attach=(AudioNativeAttach)(base+0x2aa3140)},
        .free_functor=(SpFree)(base+0x42e0d0),.factory=(AudioFactory)(base+0x28e4fa0),
        .submit=(AudioSubmit)(base+0x2a00a70),.configuration=(AudioConfiguration)(base+0x29dfeb0),
        .environment=(AudioEnvironment)(base+0x29bddb0),.lookup=(AudioLookup)(base+0x29be070),
        .settings=(AudioSettings)(base+0x925cf0),.parameters=(AudioParameters)(base+0x2a633c0),
        .detailed_state=(AudioDetailedState)(base+0x2a6aa60),.database_global=base+0xa8ac0c8,
        .counter=base+0xa8ad558,.type_info_vtable=base+0x725b330,.sweep=sp_audio_sweep};
    printf("NATIVE_AUDIO_INPUT mode=%s\n",sp_audio_sweep ? "diagnostic-sweep":"peer-rpm");
    printf("NATIVE_AUDIO_PROFILE rendering=%u configuration_local=1 car_runtime_role=7\n",AUDIO_REQUEST_RENDER_STANDALONE);
    return TRUE;
}
