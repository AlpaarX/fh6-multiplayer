#include <stdint.h>
static uintptr_t fixture_address(unsigned);
static int fixture_context(void *);
#define GARAGE_ROWS_ADDRESS(rva) fixture_address(rva)
#define GARAGE_ROWS_CONTEXT(c) fixture_context(c)
#define DllMain garage_rows_fixture_dllmain
#include "accounts/garage_rows_native.c"
#undef DllMain
#include <stdio.h>
typedef struct { uintptr_t vt;uint32_t references,model; } FixtureRow;
static struct { uintptr_t vt;uint32_t references;unsigned char padding[0x28-12];uintptr_t interface; } list;
static FixtureRow cars[3];static unsigned row_gets,releases,model_reads,owner=1;
static int fixture_context(void *c) { (void)c;return owner; }
static void check(int ok) { if(!ok)ExitProcess(2); }
static uint32_t fixture_count(void *p) { check(p==(char *)&list+0x28);return 3; }
static void **fixture_get(void *p,void **out,uint32_t index)
{ check(p==(char *)&list+0x28 && index<3);*out=&cars[index];++cars[index].references;++row_gets;return out; }
static uint32_t fixture_model(void *p,const char *label)
{ check(label==(const char *)(image+0x64802F8));++model_reads;return ((FixtureRow *)p)->model; }
static void fixture_release(void *p) { (void)p;++releases; }
static uintptr_t fixture_address(unsigned rva)
{
    switch(rva) {
    case 0x4EB450:return (uintptr_t)fixture_count;
    case 0x4DAC00:return (uintptr_t)fixture_get;
    case 0x30B3B70:return (uintptr_t)fixture_model;
    case 0x441840:return (uintptr_t)fixture_release;
    default:ExitProcess(2);
    }
}
void entry(void)
{
    image=UINT64_C(0x140000000);list.vt=image+0x7031DB0;list.interface=image+0x7031E30;list.references=1;
    for(unsigned i=0;i<3;i++)cars[i]=(FixtureRow){image+0x6E25248,1,i==1 ? 777:3176};
    GarageRowsAPI api={context,count,get,kind,model,release,NULL};GarageRowsResult result={0};started=GetTickCount64();
    check(garage_rows_observe(&api,&list,3176,&result));
    check(result.total==3 && result.matching==2 && result.other==1 && row_gets==3 && model_reads==3 && !releases);
    for(unsigned i=0;i<3;i++)check(cars[i].references==1);
    owner=0;check(!garage_rows_observe(&api,&list,3176,&result) && row_gets==3);owner=1;
    list.interface=0;check(!garage_rows_observe(&api,&list,3176,&result) && row_gets==3);list.interface=image+0x7031E30;
    cars[1].vt=image+0x6E25250;check(garage_rows_observe(&api,&list,3176,&result));check(result.presentation==1 && result.matching==2);
    for(unsigned i=0;i<3;i++)check(cars[i].references==1);
    Work stack={&table};Work *copy=clone(&stack,NULL);check(copy && copy->vtable==&table);destroy(copy,1);
    puts("garage native row ABI: UI owner, interface/out/index arguments, typed ModelId, balanced references and work clone PASS");
    fflush(NULL);ExitProcess(0);
}
