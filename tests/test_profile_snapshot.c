#include <assert.h>
#include <stdio.h>
#include "profiles/snapshot.h"
int main(void)
{
    unsigned char data[1024]="FH6SAVE1";profile_put32(data+8,0);
    assert(profile_snapshot_valid(data,12));assert(!profile_snapshot_valid(data,13));
    const char *valid[]={"User_123/C_ProfileData","SaveVersion/SaveVersion","a/COM10", "Livery_4222/header"};
    const char *invalid[]={"../x","/x","x/","x//y","x\\y","x:ads","nul","CON.txt","x/COM1.txt","x/LPT9","x.","x ","a\001b"};
    for(unsigned i=0;i<sizeof(valid)/sizeof(*valid);i++)assert(profile_name(valid[i],strlen(valid[i])));
    for(unsigned i=0;i<sizeof(invalid)/sizeof(*invalid);i++)assert(!profile_name(invalid[i],strlen(invalid[i])));
    assert(!profile_name("a\0b",3));
    profile_put32(data+8,1);data[12]=1;data[13]=0;profile_put32(data+14,3);data[18]='a';memcpy(data+19,"abc",3);
    assert(profile_snapshot_valid(data,22));assert(!profile_snapshot_valid(data,21));
    profile_put32(data+8,2);data[22]=1;data[23]=0;profile_put32(data+24,0);data[28]='A';
    assert(!profile_snapshot_valid(data,29));
    puts("PROFILE_SNAPSHOT_BOUNDS_PATHS_ALIASES=PASS");return 0;
}
