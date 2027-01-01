#pragma once
static BOOL trainer_money_probe_observed,trainer_money_last_applied;
static struct {
    HANDLE thread,process;volatile LONG cancel;ULONG_PTR base,profile,context,cell;
    unsigned matches,amount,operation;BOOL success;
} trainer_profile_scan;
static BOOL trainer_profile_member_host(HANDLE process,ULONG_PTR map,ULONG_PTR base,const char *name,unsigned length,ULONG_PTR *value)
{
    uint64_t head=0,count=0,root=0;
    if(!equal_memory(process,map,&(ULONG_PTR){base+0x64a8cf0},8) || !read_exact(process,map+8,&head,8) ||
       !read_exact(process,map+16,&count,8) || !head || count>8192 || !read_exact(process,head+8,&root,8))return FALSE;
    uint64_t stack[64],node=root;unsigned pending=0,visited=0;
    while(node!=head || pending) {
        while(node!=head) {
            if(node<0x10000 || node>=0x800000000000ULL || pending==64 || ++visited>count)return FALSE;
            stack[pending++]=node;
            if(!read_exact(process,node,&node,8))return FALSE;
        }
        node=stack[--pending];char text[65];ULONG_PTR vt=0;
        if(!read_exact(process,node+36,text,sizeof(text)) || !read_exact(process,node+0x70,&vt,8))return FALSE;
        if(length<sizeof(text) && !memcmp(text,name,length) && !text[length] && vt==base+0x6c96ca8) { *value=node+0x70;return TRUE; }
        if(!read_exact(process,node+16,&node,8))return FALSE;
    }
    return FALSE;
}
static BOOL trainer_profile_candidate(HANDLE process,ULONG_PTR base,ULONG_PTR profile,ULONG_PTR *context,ULONG_PTR *cell)
{
    ULONG_PTR root=0,main=0,map=0;uint32_t kind=0;unsigned char loaded=0;
    return equal_memory(process,profile,&(ULONG_PTR){base+0x64a8d18},8) &&
        read_exact(process,profile+0x88,&loaded,1) && loaded==1 && read_pointer(process,profile+0x58,&root) &&
        trainer_profile_member_host(process,root,base,"Main",4,&main) && read_exact(process,main+16,&kind,4) && kind==15 &&
        read_pointer(process,main+8,&map) && trainer_profile_member_host(process,map,base,"Credits",7,context) &&
        read_exact(process,*context+16,&kind,4) && kind==17 && read_pointer(process,*context+8,cell) &&
        read_exact(process,*cell+8,&root,8) && root && root<=UINT32_MAX;
}
static DWORD WINAPI trainer_profile_search(void *unused)
{
    (void)unused;unsigned char *buffer=HeapAlloc(GetProcessHeap(),0,0x10000);if(!buffer)return 1;
    uint64_t scanned=0,skipped=0;unsigned regions=0,candidates=0;
    ULONG_PTR address=0,needle=trainer_profile_scan.base+0x64a8d18;ULONGLONG deadline=GetTickCount64()+120000;
    while(!InterlockedCompareExchange(&trainer_profile_scan.cancel,0,0) && GetTickCount64()<deadline) {
        MEMORY_BASIC_INFORMATION region;
        if(VirtualQueryEx(trainer_profile_scan.process,(void *)address,&region,sizeof(region))!=sizeof(region))break;
        ULONG_PTR begin=(ULONG_PTR)region.BaseAddress,end=begin+region.RegionSize;
        if(end<=address || end>=0x800000000000ULL)break;
        DWORD protection=region.Protect&255;
        if(region.State==MEM_COMMIT && region.Type==MEM_PRIVATE && !(region.Protect&PAGE_GUARD) &&
           (protection==PAGE_READWRITE || protection==PAGE_WRITECOPY) && region.RegionSize<=1024ULL*1024*1024) {
            for(ULONG_PTR at=begin;at<end && GetTickCount64()<deadline && !InterlockedCompareExchange(&trainer_profile_scan.cancel,0,0);at+=0x10000) {
                SIZE_T size=end-at<0x10000 ? end-at:0x10000;
                if(!read_exact(trainer_profile_scan.process,at,buffer,size))continue;
                scanned+=size;
                for(SIZE_T offset=0;offset+8<=size;offset+=8) {
                    ULONG_PTR candidate=0;memcpy(&candidate,buffer+offset,8);if(candidate!=needle)continue;++candidates;
                    ULONG_PTR context=0,cell=0;
                    if(trainer_profile_candidate(trainer_profile_scan.process,trainer_profile_scan.base,at+offset,&context,&cell)) {
                        ++trainer_profile_scan.matches;trainer_profile_scan.profile=at+offset;trainer_profile_scan.context=context;trainer_profile_scan.cell=cell;
                    }
                }
            }
        }
        ++regions;if(region.RegionSize>1024ULL*1024*1024)skipped+=region.RegionSize;
        address=end;
    }
    trainer_profile_scan.success=trainer_profile_scan.matches==1 && GetTickCount64()<deadline;
    printf("TRAINER_PROFILE_SCAN regions=%u scanned_mb=%llu skipped_large_mb=%llu candidates=%u matches=%u success=%u\n",regions,scanned/1048576,skipped/1048576,candidates,trainer_profile_scan.matches,trainer_profile_scan.success);fflush(NULL);
    HeapFree(GetProcessHeap(),0,buffer);return 0;
}
static void trainer_profile_close(void)
{
    if(trainer_profile_scan.thread) {
        InterlockedExchange(&trainer_profile_scan.cancel,1);WaitForSingleObject(trainer_profile_scan.thread,INFINITE);
        CloseHandle(trainer_profile_scan.thread);trainer_profile_scan.thread=NULL;
    }
    if(trainer_profile_scan.process)CloseHandle(trainer_profile_scan.process);trainer_profile_scan.process=NULL;
}
static BOOL trainer_profile_start(HANDLE process,ULONG_PTR base,unsigned amount,unsigned operation)
{
    trainer_profile_close();memset(&trainer_profile_scan,0,sizeof(trainer_profile_scan));
    if(!DuplicateHandle(GetCurrentProcess(),process,GetCurrentProcess(),&trainer_profile_scan.process,0,FALSE,DUPLICATE_SAME_ACCESS))return FALSE;
    trainer_profile_scan.base=base;trainer_profile_scan.amount=amount;trainer_profile_scan.operation=operation;
    trainer_profile_scan.thread=CreateThread(NULL,0,trainer_profile_search,NULL,0,NULL);
    if(!trainer_profile_scan.thread) { trainer_profile_close();return FALSE; }return TRUE;
}
