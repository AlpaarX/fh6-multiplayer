/* Post-proof fixture for the actual startup native implementation.
 * All Win32 reads/writes below target this fixture process only. No FH6 access.
 * Caller validation refuses unknown contexts BEFORE any config mutation. */
#include "startup/startup_native.c"

#define CONFIG_BYTES 0x890
static const char native_path[]="game:\\media\\UI\\videos\\T10_MS_Combined.bk2";
static const char spinner_path[]="game:\\media\\UI\\Textures\\Data_Bound\\UI_Symbols\\LoadingSpinner_Lg.png";
static unsigned checks,native_calls;
static uintptr_t fixture_slot;
static StartupShared fixture_shared;
static void check_at(int yes,unsigned line)
{
    ++checks;
    if(!yes) {printf("startup intro fixture FAILED line %u\n",line);fflush(NULL);ExitProcess(2);}
}
#define check(x) check_at((x),__LINE__)
static void put32(unsigned char *p,size_t at,uint32_t value) {memcpy(p+at,&value,4);}
static void put64(unsigned char *p,size_t at,uint64_t value) {memcpy(p+at,&value,8);}
static void put_double(unsigned char *p,size_t at,double value) {memcpy(p+at,&value,8);}
static void valid_config(unsigned char *p)
{
    memset(p,0xA7,CONFIG_BYTES);
    put32(p,0x880,3);put32(p,0x884,0x00010100);
    for(unsigned i=0;i<3;i++) {
        size_t at=0x90+(size_t)i*0x110;
        put32(p,at+0x10,i==2?2:1);
        put_double(p,at+0x18,i==2?6.0:0.0);
        if(i==2)put64(p,at+0x20,UINT64_C(0x40364cccc0000000));
        else put_double(p,at+0x20,6.0);
    }
    size_t path=0x90+2*0x110+0x40;
    put64(p,path,(uintptr_t)native_path);
    put64(p,path+16,sizeof(native_path)-1);put64(p,path+24,47);
    path=0x110+0xD0;
    put64(p,path,(uintptr_t)spinner_path);
    put64(p,path+16,sizeof(spinner_path)-1);put64(p,path+24,sizeof(spinner_path)+15);
    /* Distinct external references and inline string bytes must move intact. */
    put64(p,0xF0,UINT64_C(0x1111222233334444));
    put64(p,0x110+0xF0,UINT64_C(0x5555666677778888));
    memset(p+0x68,0,16);p[0x68]='A';put64(p,0x78,1);put64(p,0x80,15);
    memset(p+0x110+0x68,0,16);p[0x110+0x68]='B';put64(p,0x110+0x78,1);put64(p,0x110+0x80,15);
}
static void expect_spinner_only(const unsigned char *before,const unsigned char *after)
{
    unsigned char expected[CONFIG_BYTES];memcpy(expected,before,sizeof(expected));
    memcpy(expected,before+0x110,0x110);memcpy(expected+0x110,before,0x110);
    put32(expected,0x880,1);
    check(!memcmp(expected,after,sizeof(expected)));
    check(!memcmp(before+0x220,after+0x220,0x660));
    check(entries==1 && diagnostic.count==3 && diagnostic.reserved==7);
    check(field64(after,0xF0)==UINT64_C(0x5555666677778888));
    check(field64(after,0x110+0xF0)==UINT64_C(0x1111222233334444));
    check(after[0x68]=='B' && after[0x110+0x68]=='A');
}
static void reject(unsigned char *p,unsigned reason)
{
    unsigned char before[CONFIG_BYTES];memcpy(before,p,sizeof(before));
    check(!inspect_config(p));check(diagnostic.refusal==reason);
    check(!memcmp(before,p,sizeof(before)));
}
static void spinner_contract(void)
{
    unsigned char *p=VirtualAlloc(NULL,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    check(p!=NULL);unsigned char before[CONFIG_BYTES];
    valid_config(p);memcpy(before,p,sizeof(before));check(inspect_config(p));expect_spinner_only(before,p);
    check(diagnostic.refusal==0 && diagnostic.flags==0x00010100 && diagnostic.failed_entry==UINT32_MAX);
    /* Counts/locales and render flags are exact; unsupported shapes must not
     * receive a partial timing/count edit. */
    const uint32_t bad_counts[]={0,2,5,9};
    for(unsigned i=0;i<sizeof(bad_counts)/sizeof(bad_counts[0]);i++) {
        valid_config(p);put32(p,0x880,bad_counts[i]);reject(p,3);
    }
    valid_config(p);put32(p,0x884,0x00000100);reject(p,10);
    valid_config(p);put32(p,0x884,0x01010100);reject(p,10);
    for(unsigned i=0;i<3;i++) {
        valid_config(p);put32(p,0x90+i*0x110+0x10,0);reject(p,4);
    }
    /* Reproduce the original mistaken sequential-overlay assumption. */
    valid_config(p);put_double(p,0x90+0x110+0x18,6);reject(p,6);
    valid_config(p);put_double(p,0x90+2*0x110+0x18,0);reject(p,6);
    valid_config(p);put_double(p,0x90+0x18,1e-15);reject(p,6);
    valid_config(p);put_double(p,0x90+0x20,0);reject(p,5);
    valid_config(p);put64(p,0x90+0x110+0x20,UINT64_C(0x7FF8000000000000));reject(p,5);
    valid_config(p);put_double(p,0x90+2*0x110+0x20,22.3);reject(p,7);
    size_t path=0x90+2*0x110+0x40;
    valid_config(p);put64(p,path+16,sizeof(native_path)-2);reject(p,8);
    valid_config(p);put64(p,path+24,15);reject(p,8);
    valid_config(p);put64(p,path+24,1048577);reject(p,8);
    valid_config(p);put64(p,path,0);reject(p,9);
    char other_path[sizeof(native_path)];memcpy(other_path,native_path,sizeof(other_path));other_path[0]='G';
    valid_config(p);put64(p,path,(uintptr_t)other_path);reject(p,9);
    path=0x110+0xD0;
    valid_config(p);put64(p,path+16,sizeof(spinner_path)-2);reject(p,11);
    valid_config(p);put64(p,path+24,15);reject(p,11);
    valid_config(p);put64(p,path+24,1048577);reject(p,11);
    valid_config(p);put64(p,path,0);reject(p,12);
    char wrong_spinner[sizeof(spinner_path)];memcpy(wrong_spinner,spinner_path,sizeof(wrong_spinner));wrong_spinner[0]='G';
    valid_config(p);put64(p,path,(uintptr_t)wrong_spinner);reject(p,12);
    valid_config(p);memcpy(before,p,sizeof(before));DWORD old=0;
    check(VirtualProtect(p,0x1000,PAGE_READONLY,&old));
    check(!inspect_config(p) && diagnostic.refusal==1);check(!memcmp(before,p,sizeof(before)));
    check(VirtualProtect(p,0x1000,PAGE_READWRITE,&old));
    check(!inspect_config(NULL) && diagnostic.refusal==1);
    check(VirtualFree(p,0,MEM_RELEASE));
}
static void native_builder(void *p,uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
    check(a==11 && b==22 && c==33 && d==44);++native_calls;valid_config(p);
}
static void foreign_builder(void *p,uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{(void)p;(void)a;(void)b;(void)c;(void)d;ExitProcess(3);}
static void wrapper_state(void)
{
    memset(&fixture_shared,0,sizeof(fixture_shared));memset(&diagnostic,0,sizeof(diagnostic));
    fixture_shared.magic=STARTUP_MAGIC;fixture_shared.bytes=sizeof(fixture_shared);
    fixture_shared.enabled=1;fixture_shared.producer=GetCurrentProcessId();
    began=GetTickCount64();fixture_shared.heartbeat=began;
    shared=&fixture_shared;producer=0;original=native_builder;
    running=retired=called=completed=entries=changed=restored=error=status=0;hooked=1;
    fixture_slot=(uintptr_t)startup_builder;image=(uintptr_t)&fixture_slot-0xA810EA8;
}
static void callback_contract(void)
{
    mutex=CreateMutexW(NULL,FALSE,NULL);check(mutex!=NULL);
    unsigned char p[CONFIG_BYTES],before[CONFIG_BYTES];
    wrapper_state();valid_config(before);
    unsigned previous_calls=native_calls;
    startup_builder(p,11,22,33,44);
    /* This direct fixture caller is NOT the native viewport call site. Its
     * config must remain untouched even when every configuration guard passes. */
    check(native_calls==previous_calls+1);check(!memcmp(before,p,sizeof(p)));
    check(called==1 && completed==1 && changed==0 && restored==1 && status==4 && error==4);
    check(diagnostic.refusal==13 && !diagnostic.owner_valid);
    check(fixture_slot==(uintptr_t)native_builder);
    check(shared->changed==0 && shared->entries==0 && shared->restored==1 && shared->diagnostic.refusal==13);
    /* A cached callback can run after retirement; it still forwards the real
     * builder, but must not shorten/replace its fresh native configuration. */
    retired=1;memset(p,0,sizeof(p));startup_builder(p,11,22,33,44);
    check(native_calls==previous_calls+2);check(!memcmp(p,before,sizeof(p)));
    check(fixture_slot==(uintptr_t)native_builder && entries==0);
    for(unsigned refusal=0;refusal<8;refusal++) {
        wrapper_state();
        switch(refusal) {
        case 0:shared->enabled=0;break;
        case 1:shared->heartbeat=began-2001;break;
        case 2:shared->heartbeat=began+1000;break;
        case 3:shared->magic^=1;break;
        case 4:shared->bytes-=8;break;
        case 5:producer=GetCurrentProcessId()+1;break;
        case 6:began-=60000;break;
        case 7:retired=1;break;
        }
        startup_builder(p,11,22,33,44);
        check(!memcmp(p,before,sizeof(p)));check(called==1 && completed==1 && !changed);
        check(error==5 && status==4 && restored==1 && fixture_slot==(uintptr_t)native_builder);
    }
    /* Cancellation restoration must never clobber a foreign registration. */
    wrapper_state();fixture_slot=(uintptr_t)foreign_builder;restore();
    check(fixture_slot==(uintptr_t)foreign_builder && restored==0 && error==7 && status==7);
    wrapper_state();restore();restore();
    check(fixture_slot==(uintptr_t)native_builder && restored==1 && error==0);
    CloseHandle(mutex);mutex=NULL;
}
static void selection_contract(void)
{
    /* Only one sparse global page is committed. All objects belong to this
     * fixture; the numeric vtable identities are never executed/dereferenced. */
    unsigned char *base=VirtualAlloc(NULL,0xAB72000,MEM_RESERVE,PAGE_NOACCESS);
    check(base!=NULL);
    unsigned char *global=VirtualAlloc(base+0xAB70000,0x1000,MEM_COMMIT,PAGE_READWRITE);
    check(global==base+0xAB70000);
    unsigned char page[0x500]={0},collection[0x60]={0},list[0x40]={0};
    unsigned char storage[0x30]={0},array[8]={0},item[0x58]={0},dp[0x90]={0},boxed[0x28]={0},values[32]={0};
    uintptr_t b=(uintptr_t)base;int32_t selected=-1;
    put64(page,0x4C8,(uintptr_t)collection);put64(collection,0,b+0x6E26E30);put64(collection,0x48,(uintptr_t)list);
    put64(list,0,b+0x6E27BB0);put32(list,0x28,4);put64(list,0x20,(uintptr_t)storage);
    put64(storage,0,b+0x6E27C60);put64(storage,0x20,(uintptr_t)array);put64(array,0,(uintptr_t)item);
    put64(item,0,b+0x6D44A70);put32(item,0x48,0);
    put64(global,0x6D0,(uintptr_t)dp);put64(dp,0,b+0x6D8B710);put64(dp,0x38,b+0x6C2AA18);
    uint16_t property=1839;memcpy(dp+0x80,&property,2);
    put64(page,0x38,(uintptr_t)values);put32(page,0x44,0xABC00001);
    put32(values,0,0xB204000B);put32(values,4,0xA7330000|property);put64(values,8,(uintptr_t)boxed);
    put64(boxed,0,b+0x63FFCA8);put32(boxed,0x20,0);
    check(startup_flow_continue_selected(b,(uintptr_t)page,&selected) && selected==0);
    put32(values,0,0xFFFF000B);check(startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(values,0,0x0000001B);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(values,0,0x0000000B);
    put32(boxed,0x20,1);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(boxed,0x20,UINT32_MAX);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(boxed,0x20,0);put64(boxed,0,b+0x63FFCB0);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put64(boxed,0,b+0x63FFCA8);put32(item,0x48,3);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(item,0x48,0);put32(list,0x28,2);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(list,0x28,5);check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(list,0x28,4);put32(values,4,0xA7330000|(property+1));check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(values,4,0xA7330000|property);memcpy(values+16,values,16);put32(page,0x44,2);
    check(!startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    put32(page,0x44,1);check(startup_flow_continue_selected(b,(uintptr_t)page,&selected));
    check(VirtualFree(base,0,MEM_RELEASE));
}
void entry(void)
{
    spinner_contract();callback_contract();selection_contract();
    printf("startup spinner actual-native contract PASS (%u checks); no game access\n",checks);
    fflush(NULL);ExitProcess(0);
}
