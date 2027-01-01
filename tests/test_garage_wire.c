#include "accounts/garage_wire.h"
unsigned fixture_size(void) { return sizeof(GarageView); }
void fixture_begin(GarageView *g,const unsigned char *session) { garage_view_begin(g,session); }
void fixture_leave(GarageView *g) { garage_view_leave(g); }
int fixture_request(GarageView *g,const unsigned char *nonce,unsigned char *out) { return garage_wire_request(g,nonce,out); }
int fixture_receive(GarageView *g,const void *raw,unsigned bytes,uint64_t now) { return garage_wire_receive(g,raw,bytes,now); }
int fixture_current(const GarageView *g,const unsigned char *session,uint64_t now) { return garage_view_current(g,session,now); }
int fixture_owns(const GarageView *g,const unsigned char *session,uint64_t now,uint32_t model) { return garage_view_owns_model(g,session,now,model); }
