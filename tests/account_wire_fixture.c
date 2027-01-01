#include <stdio.h>
#include "accounts/account_wire.h"
int main(void)
{
    unsigned char data[ACCOUNT_WIRE_MAX+1],session[16]={1},nonce[16]={2};
    unsigned bytes=(unsigned)fread(data,1,sizeof(data),stdin);AccountSnapshot s;
    if(!account_wire_read(&s,data,bytes,session,nonce))return 2;
    printf("%llu %u %u %u %u %s\n%s\n",(unsigned long long)s.revision,s.credits,s.xp,s.level,s.xp_per_level,s.account,s.name);
    return 0;
}
