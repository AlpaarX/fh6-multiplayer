#pragma once
/* Captured subscription-layout fixture: pointer metadata only. */
static struct { uintptr_t address;uint64_t value; } memory[80];static unsigned words;
static void put(uintptr_t at,uint64_t value) { memory[words].address=at;memory[words++].value=value; }
static int read_word(void *context,uintptr_t at,uint64_t *out)
{ (void)context;for(unsigned i=0;i<words;i++)if(memory[i].address==at) { *out=memory[i].value;return 1; }return 0; }
static void vector(uintptr_t at,uintptr_t data,uintptr_t item)
{ put(at,data);put(at+8,data+8);put(at+16,data+8);put(data,item); }
static void fixture(uintptr_t base,uintptr_t bar_address)
{
    words=0;put(base+0xA882A18,0x10000);put(0x10008,0x20000);put(0x20148,0x30000);
    put(base+0x6D38988,0x10);put(base+0x6D38990,0x11);put(0x30058,0x110000);put(0x30080,1);
    put(0x30068,0x120000);put(0x30070,0x120020);put(0x30078,0x120020);
    put(0x120000,0x130000);put(0x120008,0x130000);put(0x120010,0x140000);put(0x120018,0x140000);
    put(0x130010,0x10);put(0x130018,0);put(0x140010,0x11);put(0x140018,0);
    vector(0x30090,0x40000,0x50000);vector(0x50050,0x60000,0x70000);vector(0x70038,0x80000,0x90000);
    put(0x90000,base+0x6E19140);put(0x90040,0xA0000);put(0xA0000,base+0x6E19A80);put(0xA0040,0xB0000);
    put(0xB0000,base+0x6C178A0);put(0xB0078,0xC0000);put(0xC0000,base+0x6D41870);put(0xC0008,bar_address);
    put(bar_address,base+0x6D3B310);put(bar_address+0xF0,0xE0000);put(0xE0000,0xF0000);put(0xF0000,base+0x6C16B58);put(0xF0008,0x20000);
}
