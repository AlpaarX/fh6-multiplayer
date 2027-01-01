#include <stdint.h>
#include <string.h>
#include "accounts/car_wire.h"
int fixture_request(CarUse *s,uint64_t stream,uint32_t model,const unsigned char *nonce,unsigned char *out)
{ return car_use_request(s,stream,model,nonce,out); }
int fixture_request_instance(CarUse *s,uint64_t stream,uint32_t model,const unsigned char *nonce,
                             const unsigned char *instance,unsigned char *out)
{ return car_use_request_instance(s,stream,model,nonce,instance,out); }
size_t fixture_car_use_size(void) { return sizeof(CarUse); }
int fixture_receive(CarUse *s,const unsigned char *session,const void *raw,unsigned bytes,uint64_t now)
{ return car_use_receive(s,session,raw,bytes,now); }
int fixture_allowed(const CarUse *s,uint64_t stream,uint32_t model,uint64_t now)
{ return car_use_allowed(s,stream,model,now); }
