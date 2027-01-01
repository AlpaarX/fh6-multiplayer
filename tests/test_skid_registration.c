#define _GNU_SOURCE
#include <sys/mman.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ABI __attribute__((ms_abi))
static unsigned refs,initialized,cleared;static void *producer;
static void ABI retain(void *object) { assert(object);++refs; }
static void ABI release(void *object) { assert(object && refs);--refs; }
static void ABI initialize(void *p,unsigned slot) { assert(p==producer && slot==3);++initialized; }
static void ABI clear(void *p,unsigned slot) { assert(p==producer && slot==3);++cleared; }
static void *load(uintptr_t address,unsigned offset,const char *path)
{
    void *p=mmap((void *)address,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(p==(void *)address);FILE *f=fopen(path,"rb");assert(f);
    size_t bytes=fread((unsigned char *)p+offset,1,4096-offset,f);
    assert(bytes>=128 && bytes<1024 && fgetc(f)==EOF);fclose(f);
    assert(!mprotect(p,4096,PROT_READ|PROT_EXEC));return p;
}
int main(int argc,char **argv)
{
    assert(argc==3);void *a=load(UINT64_C(0x142a47000),0x50,argv[1]);
    void *b=load(UINT64_C(0x142a51000),0x650,argv[2]);
    unsigned char *manager=calloc(1,0x156600);assert(manager);producer=manager+0x156540;
    void *physics_table[4]={NULL,NULL,retain,release};void *physics_object=physics_table;
    void *physics=&physics_object;
    void *queue_table[5]={NULL,NULL,NULL,initialize,clear};*(void **)producer=queue_table;
    for(unsigned i=0;i<3;i++)*(void **)(manager+8+i*16)=(void *)(uintptr_t)(0x10000+i*16);
    typedef void (ABI *Register)(void *,void **,unsigned char);
    typedef void (ABI *Remove)(void *,void **);
    Register add=(Register)((unsigned char *)a+0x50);Remove remove=(Remove)((unsigned char *)b+0x650);
    add(manager,&physics,0);
    assert(refs==1 && initialized==1 && *(void **)(manager+8+3*16)==physics && !*(uint32_t *)(manager+16+3*16));
    add(manager,&physics,1);assert(refs==1 && initialized==1 && !*(uint32_t *)(manager+16+3*16));
    remove(manager,&physics);assert(!refs && cleared==1 && !*(void **)(manager+8+3*16));
    remove(manager,&physics);assert(!refs && cleared==1);
    for(unsigned i=3;i<42;i++)*(void **)(manager+8+i*16)=(void *)(uintptr_t)(0x10000+i*16);
    add(manager,&physics,0);assert(!refs && initialized==1);
    free(manager);munmap(a,4096);munmap(b,4096);
    puts("SKID_CAPTURED_REGISTER_REMOVE_REFERENCE_BALANCE_AND_CAPACITY=PASS");return 0;
}
