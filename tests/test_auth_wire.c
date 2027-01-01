#include "session/auth_wire.h"
void fixture_sha(const void *data,size_t size,unsigned char *out) { auth_sha256(data,size,out); }
void fixture_hmac(const void *key,size_t key_size,const void *data,size_t size,unsigned char *out) { auth_hmac(key,key_size,data,size,out); }
int fixture_hex(const char *text,unsigned char *out,unsigned size) { return auth_hex(text,out,size); }
void fixture_hello(unsigned char *out,const unsigned char *id,const unsigned char *nonce,const unsigned char *digest) { auth_hello(out,id,nonce,digest); }
int fixture_proof(unsigned char *out,const unsigned char *hello,const void *challenge,unsigned size,const unsigned char *key) { return auth_proof(out,hello,challenge,size,key); }
int fixture_accept(AuthSession *session,uint32_t *slot,uint64_t *epoch,unsigned char *room,const unsigned char *hello,const unsigned char *proof,const void *accept,unsigned size,const unsigned char *key) { return auth_accept(session,slot,epoch,room,hello,proof,accept,size,key); }
unsigned fixture_wrap(AuthSession *session,const void *data,unsigned size,unsigned char *out) { return auth_wrap(session,data,size,out); }
unsigned fixture_unwrap(AuthSession *session,const void *data,unsigned size,unsigned char *out) { return auth_unwrap(session,data,size,out); }
int fixture_renew_init(AuthRenewal *renewal,uint64_t now) { return auth_renewal_init(renewal,now); }
int fixture_renew_due(const AuthRenewal *renewal,uint64_t now) { return auth_renewal_due(renewal,now); }
int fixture_renew_begin(AuthRenewal *renewal,uint64_t now,const unsigned char *nonce) { return auth_renewal_begin(renewal,now,nonce); }
unsigned fixture_renew_request(AuthRenewal *renewal,uint64_t now,unsigned char *out) { return auth_renewal_request(renewal,now,out); }
int fixture_renew_receive(AuthRenewal *renewal,uint64_t now,const void *data,unsigned size) { return auth_renewal_receive(renewal,now,data,size); }
void fixture_cap_request(unsigned char *out,const unsigned char *nonce) { auth_capabilities_request(out,nonce); }
int fixture_cap_receive(const unsigned char *nonce,const void *data,unsigned size) { return auth_capabilities_receive(nonce,data,size); }
