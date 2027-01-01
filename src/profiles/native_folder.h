#pragma once
/* The supported PC game's storage instance checks its requested root against
 * GetFolder unless the provider manages the root. Select that existing native
 * route for this instance; let the game assign/mount the returned root itself.
 * No instruction, global table, Xbox folder or std::string is overwritten. */
static void *profile_root_context,*profile_root_return;
static DWORD profile_root_thread;
static void *profile_root_shadow;
static void *profile_root_owner;
static BOOL profile_read_local(const void *address,void *out,SIZE_T bytes)
{
    SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),address,out,bytes,&got) && got==bytes;
}
static BOOL WINAPI profile_provider_manages_root(void *unused)
{ (void)unused;return TRUE; }
static BOOL profile_root_install(void *owner,void **original,SIZE_T count)
{
    if(profile_root_shadow || count<39 || count>256)return FALSE;
    SIZE_T bytes=(count+1)*sizeof(void *);
    void **copy=VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!copy)return FALSE;
    if(!profile_read_local(original-1,copy,bytes)) { VirtualFree(copy,0,MEM_RELEASE);return FALSE; }
    copy[39]=(void *)profile_provider_manages_root;
    DWORD old;
    if(!VirtualProtect(copy,bytes,PAGE_READONLY,&old) ||
       InterlockedCompareExchangePointer((void *volatile *)owner,copy+1,original)!=original) {
        VirtualFree(copy,0,MEM_RELEASE);return FALSE;
    }
    /* The storage object and provider live for the game process lifetime.
     * Keep the table until process teardown, including pending native calls. */
    profile_root_shadow=copy;profile_root_owner=owner;return TRUE;
}
static BOOL profile_root_redirect(const void *args)
{
    ULONG_PTR base=(ULONG_PTR)GetModuleHandleW(NULL);
    if((ULONG_PTR)profile_root_return!=base+0x2b9129c)return TRUE; /* Other API callers/fixtures. */
    if(profile_root_thread!=GetCurrentThreadId())return FALSE;
    DWORD pe_offset=0,timestamp=0,image_size=0;ULONG_PTR owner=0,vt=0;char *requested=NULL;
    static const unsigned char call[]={0x48,0x8d,0x4d,0x90,0xe8,0x7e,0xd0,0x27,0x03};
    unsigned char actual[sizeof(call)];
    if(!profile_read_local((void *)(base+0x3c),&pe_offset,4) || pe_offset>4096 ||
       !profile_read_local((void *)(base+pe_offset+8),&timestamp,4) || timestamp!=0x6aba8552 ||
       !profile_read_local((void *)(base+pe_offset+0x50),&image_size,4) || image_size!=0xb3c0000 ||
       !profile_read_local((void *)(base+0x2b91293),actual,sizeof(actual)) || memcmp(actual,call,sizeof(call)) ||
       !profile_read_local((char *)args+16,&requested,8) || !requested ||
       !profile_read_local((char *)profile_root_context+0x88,&owner,8) || !owner ||
       !profile_read_local((void *)owner,&vt,8))return FALSE;
    if(profile_root_shadow)return (void *)owner==profile_root_owner && (void *)vt==(void **)(profile_root_shadow)+1;
    if(vt<base+0x639c008 || vt>=base+0x8f10000)return FALSE;
    struct { char *data;uint64_t unused,length,capacity; } root;
    if(!profile_read_local((void *)(owner+0xb8),&root,sizeof(root)) || root.capacity<16 ||
       root.length<4 || root.length>=1024 || root.length>root.capacity || root.data!=requested)return FALSE;
    char text[1024];
    if(!profile_read_local(requested,text,root.length+1) || text[root.length] || text[1]!=':' || text[2]!='\\')return FALSE;
    SIZE_T count=0;ULONG_PTR method=0;
    for(;count<256;count++) {
        if(!profile_read_local((void *)(vt+count*8),&method,8))return FALSE;
        if(method<base+0x1000 || method>=base+0x639c000)break;
    }
    if(count<39 || count==256)return FALSE;
    return profile_root_install((void *)owner,(void **)vt,count);
}
