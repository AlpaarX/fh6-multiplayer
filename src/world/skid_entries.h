#pragma once
static BOOL skid_native_preflight(Experiment *e,ULONG_PTR base,SkidNative *s)
{
    static const BYTE add[]={0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20};
    static const BYTE remove[]={0x40,0x56,0x48,0x83,0xec,0x20,0x4c,0x8b,0x02,0x48,0x8b,0xf1};
    static const BYTE submit[]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x30};
    static const BYTE stop[]={0x48,0x89,0x5c,0x24,0x10};
    ULONG_PTR manager=0;
    if(!read_pointer(e->process,base+0xa8ac050,&manager) ||
       !equal_memory(e->process,manager,&(ULONG_PTR){base+0x6b91b78},8) ||
       !equal_memory(e->process,manager+0x156540,&(ULONG_PTR){base+0x6b91ab8},8) ||
       !equal_memory(e->process,base+0x6b91ab8+0x18,&(ULONG_PTR){base+0x2a47130},8) ||
       !equal_memory(e->process,base+0x6b91ab8+0x20,&(ULONG_PTR){base+0x2a516e0},8) ||
       !equal_memory(e->process,base+0x6b91ab8+0x38,&(ULONG_PTR){base+0x2a55fb0},8) ||
       !equal_memory(e->process,base+0x6b91ab8+0x40,&(ULONG_PTR){base+0x2a56040},8) ||
       !equal_memory(e->process,base+0x2a47050,add,sizeof(add)) ||
       !equal_memory(e->process,base+0x2a51650,remove,sizeof(remove)) ||
       !equal_memory(e->process,base+0x2a56040,submit,sizeof(submit)) ||
       !equal_memory(e->process,base+0x2a55fb0,stop,sizeof(stop)))return FALSE;
    *s=(SkidNative){.enabled=1,.global=(void **)(base+0xa8ac050),
        .manager_vtable=base+0x6b91b78,.producer_vtable=base+0x6b91ab8,
        .add=(SkidRegister)(base+0x2a47050),.remove=(SkidUnregister)(base+0x2a51650),
        .submit=(SkidSubmit)(base+0x2a56040),.finish=(SkidStop)(base+0x2a55fb0)};
    return TRUE;
}
