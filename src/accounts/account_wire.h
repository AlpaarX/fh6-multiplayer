#pragma once
#include "accounts/account_view.h"
#include "session/auth_wire.h"
enum { ACCOUNT_REQUEST_BYTES=24,ACCOUNT_WIRE_HEADER=98,ACCOUNT_WIRE_MAX=290 };
static void account_wire_request(unsigned char out[ACCOUNT_REQUEST_BYTES],const unsigned char nonce[16])
{ memcpy(out,"FH6ACQ01",8);memcpy(out+8,nonce,16); }
static int account_wire_read(AccountSnapshot *out,const void *data,unsigned bytes,const unsigned char session[16],const unsigned char nonce[16])
{
    const unsigned char *p=data;
    if(bytes<ACCOUNT_WIRE_HEADER || bytes>ACCOUNT_WIRE_MAX || memcmp(p,"FH6ACV01",8) ||
       !auth_equal(p+8,session,16) || !auth_equal(p+24,nonce,16))return 0;
    unsigned name_bytes=p[96]|(unsigned)p[97]<<8;
    if(!name_bytes || name_bytes>=ACCOUNT_NAME_BYTES || bytes!=ACCOUNT_WIRE_HEADER+name_bytes ||
       memchr(p+ACCOUNT_WIRE_HEADER,0,name_bytes))return 0;
    AccountSnapshot s={.schema=1,.revision=auth_u64(p+40),.credits=auth_u32(p+48),.xp=auth_u32(p+52),
        .level=auth_u32(p+56),.xp_per_level=auth_u32(p+60)};
    static const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<32;i++) { s.account[i*2]=hex[p[64+i]>>4];s.account[i*2+1]=hex[p[64+i]&15]; }
    memcpy(s.name,p+ACCOUNT_WIRE_HEADER,name_bytes);
    if(!account_snapshot_valid(&s))return 0;*out=s;return 1;
}
