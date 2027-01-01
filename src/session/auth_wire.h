#pragma once
#include "session/auth_crypto.h"
enum { AUTH_HELLO=76,AUTH_CHALLENGE=72,AUTH_PROOF=156,AUTH_ACCEPT=116,AUTH_MAX_PAYLOAD=1076,AUTH_MAX_PACKET=1144 };
typedef struct {
    unsigned char session[16],tx_key[32],rx_key[32];
    uint64_t tx_sequence,rx_sequence;
} AuthSession;
static uint32_t auth_u32(const unsigned char *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static uint64_t auth_u64(const unsigned char *p)
{ return (uint64_t)auth_u32(p)|((uint64_t)auth_u32(p+4)<<32); }
static void auth_put32(unsigned char *p,uint32_t n) { for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(n>>(i*8)); }
static void auth_put64(unsigned char *p,uint64_t n) { for(unsigned i=0;i<8;i++)p[i]=(unsigned char)(n>>(i*8)); }
static int auth_nonzero(const unsigned char *p,unsigned n) { unsigned any=0;for(unsigned i=0;i<n;i++)any|=p[i];return any!=0; }
static int auth_hex(const char *text,unsigned char *out,unsigned size)
{
    if(strlen(text)!=size*2)return 0;
    for(unsigned i=0;i<size;i++) { unsigned value=0;for(unsigned j=0;j<2;j++) { unsigned char c=(unsigned char)text[i*2+j];unsigned v=c>='0'&&c<='9' ? c-'0':c>='a'&&c<='f' ? c-'a'+10:c>='A'&&c<='F' ? c-'A'+10:255;if(v>15)return 0;value=value*16+v; }out[i]=(unsigned char)value; }return 1;
}
static void auth_hello(unsigned char out[AUTH_HELLO],const unsigned char id[16],const unsigned char nonce[16],const unsigned char digest[32])
{ memcpy(out,"FH6HEL02",8);memcpy(out+8,id,16);memcpy(out+24,nonce,16);auth_put32(out+40,2);memcpy(out+44,digest,32); }
static int auth_proof(unsigned char out[AUTH_PROOF],const unsigned char hello[AUTH_HELLO],const void *input,unsigned bytes,const unsigned char key[32])
{
    const unsigned char *challenge=input;
    if(bytes!=AUTH_CHALLENGE || memcmp(challenge,"FH6CHL02",8) || !auth_equal(challenge+8,hello+24,16) || !auth_nonzero(challenge+24,16))return 0;
    memcpy(out,"FH6PRF02",8);memcpy(out+8,hello+8,68);memcpy(out+76,challenge+24,48);
    unsigned char message[15+AUTH_HELLO+48];memcpy(message,"FH6MP-client-v2",15);memcpy(message+15,hello,AUTH_HELLO);memcpy(message+15+AUTH_HELLO,challenge+24,48);
    auth_hmac(key,32,message,sizeof(message),out+124);auth_erase(message,sizeof(message));return 1;
}
static int auth_accept(AuthSession *session,uint32_t *slot,uint64_t *epoch,unsigned char room[16],const unsigned char hello[AUTH_HELLO],const unsigned char proof[AUTH_PROOF],const void *input,unsigned bytes,const unsigned char key[32])
{
    const unsigned char *accept=input;unsigned char tag[32],message[15+84];
    if(bytes!=AUTH_ACCEPT || memcmp(accept,"FH6ACC02",8) || !auth_equal(accept+8,hello+24,16) || !auth_equal(accept+24,proof+76,16) || !auth_nonzero(accept+40,16) || !auth_u64(accept+60) || auth_u32(accept+56)<1 || auth_u32(accept+56)>2)return 0;
    memcpy(message,"FH6MP-server-v2",15);memcpy(message+15,accept,84);auth_hmac(key,32,message,sizeof(message),tag);
    if(!auth_equal(tag,accept+84,32)) { auth_erase(tag,sizeof(tag));return 0; }
    AuthSession next={0};memcpy(next.session,accept+40,16);
    unsigned char derive[12+48];memcpy(derive+12,accept+8,32);memcpy(derive+44,accept+40,16);
    memcpy(derive,"FH6MP-c2s-v2",12);auth_hmac(key,32,derive,sizeof(derive),next.tx_key);
    memcpy(derive,"FH6MP-s2c-v2",12);auth_hmac(key,32,derive,sizeof(derive),next.rx_key);
    *session=next;*slot=auth_u32(accept+56);*epoch=auth_u64(accept+60);memcpy(room,accept+68,16);
    auth_erase(&next,sizeof(next));auth_erase(derive,sizeof(derive));auth_erase(tag,sizeof(tag));return 1;
}
static unsigned auth_wrap(AuthSession *s,const void *data,unsigned size,unsigned char out[AUTH_MAX_PACKET])
{
    if(!size || size>AUTH_MAX_PAYLOAD || s->tx_sequence==UINT64_MAX)return 0;
    memcpy(out,"FH6SEC02",8);memcpy(out+8,s->session,16);auth_put64(out+24,++s->tx_sequence);auth_put32(out+32,size);memcpy(out+36,data,size);auth_hmac(s->tx_key,32,out,36+size,out+36+size);return 68+size;
}
static unsigned auth_unwrap(AuthSession *s,const void *input,unsigned bytes,unsigned char out[AUTH_MAX_PAYLOAD])
{
    const unsigned char *raw=input;
    if(bytes<69 || bytes>AUTH_MAX_PACKET || memcmp(raw,"FH6SEC02",8) || !auth_equal(raw+8,s->session,16))return 0;
    unsigned size=auth_u32(raw+32);uint64_t sequence=auth_u64(raw+24);unsigned char tag[32];
    if(!size || size>AUTH_MAX_PAYLOAD || bytes!=68+size || sequence<=s->rx_sequence)return 0;
    auth_hmac(s->rx_key,32,raw,36+size,tag);int valid=auth_equal(tag,raw+36+size,32);auth_erase(tag,sizeof(tag));if(!valid)return 0;
    memcpy(out,raw+36,size);s->rx_sequence=sequence;return size;
}

/* Versioned feature negotiation inside the existing authenticated envelope. */
enum { AUTH_CAP_REQUEST=36,AUTH_CAP_REPLY=40,AUTH_CAP_VERSION=1,
       AUTH_CAP_WORLD_CONTROL=1,AUTH_CAP_RENEWAL=2,AUTH_CAP_OWNED_CARS=4,AUTH_CAP_GARAGE=8,AUTH_CAP_PURCHASE=16,AUTH_CAP_PAINT=32,
       AUTH_CAP_REQUIRED=AUTH_CAP_WORLD_CONTROL|AUTH_CAP_RENEWAL,
       AUTH_CAP_SUPPORTED=AUTH_CAP_REQUIRED|AUTH_CAP_OWNED_CARS|AUTH_CAP_GARAGE|AUTH_CAP_PURCHASE|AUTH_CAP_PAINT };
static void auth_capabilities_request(unsigned char out[AUTH_CAP_REQUEST],const unsigned char nonce[16])
{
    memcpy(out,"FH6CAP02",8);memcpy(out+8,nonce,16);auth_put32(out+24,AUTH_CAP_VERSION);
    auth_put32(out+28,AUTH_CAP_SUPPORTED);auth_put32(out+32,AUTH_CAP_REQUIRED);
}
/* 0 unrelated/malformed; -1 authenticated incompatible; 1 exact agreement. */
static int auth_capabilities_receive(const unsigned char nonce[16],const void *input,unsigned bytes)
{
    const unsigned char *raw=input;
    if(bytes!=AUTH_CAP_REPLY || memcmp(raw,"FH6CPO02",8) || !auth_equal(raw+8,nonce,16))return 0;
    uint32_t version=auth_u32(raw+24),supported=auth_u32(raw+28),selected=auth_u32(raw+32),status=auth_u32(raw+36);
    if(version!=AUTH_CAP_VERSION || status || selected!=(supported&AUTH_CAP_SUPPORTED) ||
       (selected&AUTH_CAP_REQUIRED)!=AUTH_CAP_REQUIRED)return -1;
    return 1;
}

/* Authorization lifetime is independent of admission time and transport state. */
enum { AUTH_RENEW_REQUEST=32,AUTH_RENEW_ACCEPT=36,AUTH_LIFETIME_MS=600000,AUTH_RENEW_AHEAD_MS=60000,AUTH_RETRY_MS=250 };
typedef struct {
    uint64_t deadline,confirmed_counter,pending_counter,sent;
    unsigned char nonce[16];unsigned pending;
} AuthRenewal;
static int auth_renewal_init(AuthRenewal *r,uint64_t now)
{
    if(now>UINT64_MAX-AUTH_LIFETIME_MS)return 0;
    *r=(AuthRenewal){.deadline=now+AUTH_LIFETIME_MS};return 1;
}
static int auth_renewal_due(const AuthRenewal *r,uint64_t now)
{
    return !r->pending && r->confirmed_counter<UINT64_MAX && now<r->deadline &&
        r->deadline-now<=AUTH_RENEW_AHEAD_MS;
}
static int auth_renewal_begin(AuthRenewal *r,uint64_t now,const unsigned char nonce[16])
{
    if(!auth_renewal_due(r,now) || !auth_nonzero(nonce,16))return 0;
    r->pending_counter=r->confirmed_counter+1;memcpy(r->nonce,nonce,16);r->pending=1;r->sent=0;return 1;
}
static unsigned auth_renewal_request(AuthRenewal *r,uint64_t now,unsigned char out[AUTH_RENEW_REQUEST])
{
    if(!r->pending || now>=r->deadline || (r->sent && now-r->sent<AUTH_RETRY_MS))return 0;
    memcpy(out,"FH6REN02",8);memcpy(out+8,r->nonce,16);auth_put64(out+24,r->pending_counter);r->sent=now;return AUTH_RENEW_REQUEST;
}
static int auth_renewal_receive(AuthRenewal *r,uint64_t now,const void *input,unsigned bytes)
{
    const unsigned char *raw=input;
    if(!r->pending || now>=r->deadline || bytes!=AUTH_RENEW_ACCEPT || memcmp(raw,"FH6RNO02",8) ||
       !auth_equal(raw+8,r->nonce,16) || auth_u64(raw+24)!=r->pending_counter)return 0;
    uint32_t remaining=auth_u32(raw+32);
    if(!remaining || remaining>AUTH_LIFETIME_MS || now>UINT64_MAX-remaining)return 0;
    r->deadline=now+remaining;r->confirmed_counter=r->pending_counter;r->pending_counter=0;r->sent=0;
    r->pending=0;auth_erase(r->nonce,sizeof(r->nonce));return 1;
}
