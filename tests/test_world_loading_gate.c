#include <assert.h>
#include <stdio.h>
#include "world_loading_gate.h"
enum { COUNT=32 };
static struct { uint64_t at;unsigned char bytes[16];size_t n; } segments[COUNT];
static unsigned used,writes;static uint64_t allowed;static int deny_write,deny_readback;
static const uint64_t base=0x140000000,app=0x200000,manager=0x300000,sim=0x400000,proxy=0x500000,owner=0x600000;
static void add(uint64_t at,const void *data,size_t n)
{ assert(used<COUNT && n<=16);segments[used].at=at;segments[used].n=n;memcpy(segments[used++].bytes,data,n); }
static void q(uint64_t at,uint64_t value){add(at,&value,8);}
static int read_mem(void *ctx,uint64_t at,void *data,size_t n)
{
 (void)ctx;if(deny_readback && writes && at==allowed)return 0;
 for(unsigned i=0;i<used;i++)if(at>=segments[i].at && at-segments[i].at+n<=segments[i].n){memcpy(data,segments[i].bytes+(at-segments[i].at),n);return 1;}
 return 0;
}
static int write_mem(void *ctx,uint64_t at,const void *data,size_t n)
{
 (void)ctx;assert(at==allowed && n==1);if(deny_write)return 0;
 for(unsigned i=0;i<used;i++)if(segments[i].at==at && segments[i].n==n){memcpy(segments[i].bytes,data,n);writes++;return 1;}
 return 0;
}
static WorldMemory memory={NULL,read_mem,write_mem,0x140000000};
static void setup(unsigned char enabled)
{
 used=writes=0;deny_write=deny_readback=0;allowed=owner+0x4483;
 static const unsigned char getter[]={0x48,0x8b,0x81,0x28,1,0,0,0xc3},setter[]={0x88,0x91,0x83,0x44,0,0,0xc3};
 add(base+0x9a7170,getter,sizeof(getter));add(base+0x45f98b0,setter,sizeof(setter));
 q(base+0xa82a8c0,app);q(app+0x1d0,manager);q(manager+0x128,sim);q(sim,base+0x64b0cf0);q(sim+0x200,proxy);
 q(proxy,base+0x6b91188);q(base+0x6b91188+0x440,base+0x2a4f020);q(proxy+0x20,owner);q(owner,base+0x6eba918);
 q(base+0x6eba918+0x440,base+0x45f98b0);add(allowed,&enabled,1);
}
int main(void)
{
 WorldNative state={0};unsigned char value;uint64_t actual;
 setup(1);assert(world_native_resolve(&memory,&actual,&value) && actual==owner && value==1);
 assert(world_native_disable(&memory,&state) && writes==1);assert(world_native_disable(&memory,&state) && writes==1);
 assert(world_native_restore(&memory,&state) && writes==2 && !state.active);
 setup(0);assert(world_native_disable(&memory,&state) && !writes);assert(world_native_restore(&memory,&state) && !writes);
 setup(1);deny_write=1;assert(!world_native_disable(&memory,&state) && !state.active && !writes);
 setup(1);deny_readback=1;assert(!world_native_disable(&memory,&state) && state.active && writes==1);
 deny_readback=0;assert(world_native_restore(&memory,&state) && !state.active);
 setup(1);segments[0].bytes[0]^=1;assert(!world_native_disable(&memory,&state) && !writes);
 setup(1);assert(world_native_disable(&memory,&state));segments[8].bytes[0]^=8;
 assert(!world_native_restore(&memory,&state) && state.active && writes==1);segments[8].bytes[0]^=8;
 assert(world_native_restore(&memory,&state));
 setup(2);assert(!world_native_disable(&memory,&state) && !writes);
 puts("WORLD_LOADING_GATE_FIXTURE PASS exact-single-byte baseline-zero idempotent write-refusal readback-restore fingerprint stale-world invalid-boolean");
}
