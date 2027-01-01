#define _GNU_SOURCE
#include <sys/mman.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "world/skid_marks.h"
#define ABI __attribute__((ms_abi))

/* Execute only the captured producer in this fixture process. Allocation and
 * queue ownership are host adapters; no target PID or game handles exist here. */
static struct {
    void *interface,*job;
    unsigned allocated,queued;
    NativeSkidCommand expected;
} fixture;

static void *ABI allocator(void *owner)
{ assert(owner==(unsigned char *)fixture.interface-16);return &fixture; }
static void *ABI allocate(void *owner,uint64_t size)
{
    assert(owner==&fixture && size==144 && !fixture.job);
    fixture.job=malloc((size_t)size);assert(fixture.job);
    memset(fixture.job,0xcd,(size_t)size);++fixture.allocated;return fixture.job;
}
static void ABI enqueue(void *owner,void *handler,uint64_t context,uint32_t size,void *job,unsigned char owned)
{
    assert(owner==(unsigned char *)fixture.interface-16);
    assert(handler==(void *)(uintptr_t)UINT64_C(0x142a3bb50));
    assert(context==UINT64_C(0x1122334455667788) && size==144 && owned==1);
    assert(job==fixture.job && *(uint64_t *)job==UINT64_C(0x146b91a88));
    assert(!memcmp((unsigned char *)job+16,&fixture.expected,128));
    ++fixture.queued;free(job);fixture.job=NULL;
}
static void *page(uintptr_t address)
{
    void *p=mmap((void *)address,4096,PROT_READ|PROT_WRITE,
                 MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(p==(void *)address);return p;
}
static void bridge(void *mapping,unsigned offset,void *function)
{
    unsigned char *p=(unsigned char *)mapping+offset;
    const unsigned char jump[]={0xff,0x25,0,0,0,0};
    memcpy(p,jump,sizeof(jump));memcpy(p+6,&function,8);
}
int main(int argc,char **argv)
{
    assert(argc==3);
    void *code=page(UINT64_C(0x142a56000));
    void *a=page(UINT64_C(0x14056a000));
    void *b=page(UINT64_C(0x1432d0000));
    void *q=page(UINT64_C(0x143535000));
    FILE *native=fopen(argv[1],"rb");assert(native);
    size_t bytes=fread((unsigned char *)code+0x40,1,4096-0x40,native);
    assert(bytes>128 && bytes<1024 && fgetc(native)==EOF);fclose(native);
    bridge(a,0,allocator);bridge(b,0x160,allocate);bridge(q,0x4a0,enqueue);
    assert(!mprotect(code,4096,PROT_READ|PROT_EXEC));
    assert(!mprotect(a,4096,PROT_READ|PROT_EXEC));
    assert(!mprotect(b,4096,PROT_READ|PROT_EXEC));
    assert(!mprotect(q,4096,PROT_READ|PROT_EXEC));
    FILE *capture=fopen(argv[2],"rb");assert(capture);float atlas[8];
    assert(fread(atlas,sizeof(atlas),1,capture)==1);
    _Alignas(16) unsigned char queue_interface[64]={0};
    fixture.interface=queue_interface+16;
    *(uint64_t *)(queue_interface+24)=UINT64_C(0x1122334455667788);
    for(unsigned wheel=0;wheel<4;wheel++) {
        SkidTrailRecord record;SkidVertex vertices[2];SkidGeometry geometry;
        assert(fread(&record,sizeof(record),1,capture)==1);
        assert(fread(vertices,sizeof(vertices),1,capture)==1);
        assert(skid_geometry_decode(&record,vertices,atlas,&geometry));
        assert(skid_native_command(&geometry,17,wheel,1,&fixture.expected));
        typedef void (ABI *Submit)(void *,const NativeSkidCommand *);
        ((Submit)((unsigned char *)code+0x40))(fixture.interface,&fixture.expected);
    }
    assert(fixture.allocated==4 && fixture.queued==4 && !fixture.job);
    fclose(capture);munmap(code,4096);munmap(a,4096);munmap(b,4096);munmap(q,4096);
    puts("SKID_CAPTURED_NATIVE_PRODUCER_COPY_AND_QUEUE_OWNERSHIP=PASS");return 0;
}
