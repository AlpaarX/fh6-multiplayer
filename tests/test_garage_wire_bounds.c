#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "accounts/garage_wire.h"
int main(void)
{
    GarageView *g=calloc(1,sizeof(*g));assert(g);
    unsigned char session[16],nonce[16],request[GARAGE_REQUEST_BYTES],raw[84]={0};
    memset(session,1,16);memset(nonce,2,16);garage_view_begin(g,session);
    assert(garage_wire_request(g,nonce,request));
    memcpy(raw,"FH6GIV01",8);memcpy(raw+8,session,16);memcpy(raw+24,nonce,16);
    auth_put64(raw+40,1);auth_put32(raw+52,1);auth_put32(raw+56,1);
    memset(raw+64,1,16);auth_put32(raw+80,3176);
    for(unsigned n=0;n<sizeof(raw);n++)assert(!garage_wire_receive(g,raw,n,100));
    assert(garage_wire_receive(g,raw,sizeof(raw),100));
    assert(garage_view_owns_model(g,session,100,3176));assert(!garage_view_current(g,session,2100));
    assert(garage_wire_request(g,nonce,request));auth_put32(raw+56,51);
    assert(!garage_wire_receive(g,raw,sizeof(raw),100));
    garage_view_leave(g);assert(!g->active && !g->count);free(g);
    puts("Garage wire staging/bounds: PASS");return 0;
}
