#define GARAGE_PROBE_FIXTURE_THREAD GetCurrentThreadId
#include "accounts/garage_probe.c"
static struct { uintptr_t type;unsigned refs; } source,result;
static unsigned original_calls;
static void *expected_property;
static void **fixture_getter(void **out,void *property,void *receiver)
{
    if(property!=expected_property || receiver!=&source)ExitProcess(10);
    ++original_calls;++result.refs;*out=&result;return out;
}
void entry(void)
{
    image=(uintptr_t)VirtualAlloc(NULL,0x4000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!image)ExitProcess(2);
    source.type=image+0x1000;result.type=image+0x2000;result.refs=7;
    uint64_t *table=(void *)(image+0x2000);
    for(unsigned i=0;i<GARAGE_PROBE_METHODS;i++)table[i]=image+0x3000;
    expected_property=(void *)0x1234;InterlockedExchange(&retired,0);
    for(unsigned i=0;i<3;i++) {
        originals[i]=fixture_getter;void *out=NULL;
        void **returned=forward(i,&out,expected_property,&source);
        if(returned!=&out || out!=&result || rows[i].reads!=1 ||
           rows[i].page_type!=0x1000 || rows[i].collection_type!=0x2000)ExitProcess(3);
    }
    if(original_calls!=3 || result.refs!=10 || sequence!=6 || stats[0].raw!=1 || stats[0].owner!=1 || stats[0].rejected)ExitProcess(4);
    InterlockedExchange(&retired,1);void *out=NULL;
    if(forward(0,&out,expected_property,&source)!=&out || out!=&result || rows[0].reads!=1 || result.refs!=11)ExitProcess(5);
    InterlockedExchange(&retired,0);result.type=0;
    forward(0,&out,expected_property,&source);
    if(out!=&result || rows[0].reads!=1 || result.refs!=12 || stats[0].raw!=3 || stats[0].rejected!=1)ExitProcess(6);
    VirtualFree((void *)image,0,MEM_RELEASE);
    puts("GARAGE_NATIVE_FIXTURE=PASS original-return/arguments/refcounts/metadata-only/retirement");fflush(NULL);ExitProcess(0);
}
