/* Actual host hint validator and extracted production net_car_tick, isolated
 * unnamed bridge and transport sink. No game discovery or native actions. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "native/process_support.h"
#include "accounts/car_wire.h"
#include "accounts/garage_host.h"
#define check(x) do{if(!(x)){printf("resume fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2);}}while(0)
static GarageFilterShared storage;
static struct {
 BOOL authenticated;AccountView account;GarageView garage;CarUse car;
 struct {unsigned char session[16],tx_key[32];} auth;
 uint32_t chosen_model;unsigned char chosen_instance[16];
 uint64_t stream,car_sent,car_counter;
} net;
static unsigned sends;static unsigned char sent[CAR_USE_REQUEST];
static void net_send(const void *data,unsigned bytes){check(bytes==sizeof(sent));memcpy(sent,data,bytes);++sends;}
/* Runner copies the exact current production function, not a reimplementation. */
#include "net_car_tick_fixture.h"
static uint64_t now;
static void reset(void){
 memset(&net,0,sizeof(net));memset(&storage,0,sizeof(storage));
 net.authenticated=1;net.car.supported=1;net.stream=7;net.auth.session[0]=1;
 AccountView *a=&net.account;a->active=a->ready=1;a->generation=5;a->updated=now;a->session[0]=1;a->room[0]=3;
 memset(a->account,'b',64);a->snapshot=(AccountSnapshot){.schema=1,.revision=14,.credits=23456,.level=1,.xp_per_level=1000};
 strcpy(a->snapshot.account,a->account);strcpy(a->snapshot.name,"Server");
 GarageView *v=&net.garage;v->active=v->valid=1;v->count=3;v->revision=14;v->deadline=now+2000;memcpy(v->session,a->session,16);
 v->cars[0]=(GarageEntry){.model=342,.paint_kind=1,.paint_index=2};v->cars[0].id[0]=1;
 v->cars[1]=(GarageEntry){.model=342,.paint_kind=1,.paint_index=3};v->cars[1].id[0]=2;
 v->cars[2]=(GarageEntry){.model=1064};v->cars[2].id[0]=3;
 storage.magic=GARAGE_FILTER_MAGIC;storage.bytes=sizeof(storage);storage.enabled=1;storage.heartbeat=now;
 storage.account=*a;check(garage_presentation_set(&storage.view,v,a,now));
 storage.resume_model=342;storage.resume_instance[0]=1;storage.resume_paint_kind=1;storage.resume_paint_index=2;
 garage_host.shared=&storage;garage_host.loaded=1;garage_host.selection_serial=0;
 garage_host.delivery_active=garage_host.delivery_known=0;sends=0;
}
static BOOL hint(uint32_t model,unsigned char out[16]){return garage_host_resume_selection(&net.account,&net.garage,model,now,out);}
void entry(void){
 now=GetTickCount64();garage_host.mutex=CreateMutexW(NULL,FALSE,NULL);check(garage_host.mutex);
 unsigned char out[16]={0};reset();check(hint(342,out)&&out[0]==1&&!net.car.allowed&&!sends);
 for(unsigned scenario=0;scenario<20;scenario++){
  reset();switch(scenario){
  case 0:storage.enabled=0;break;case 1:storage.heartbeat=now+1;break;
  case 2:storage.heartbeat=now-GARAGE_FILTER_TTL-1;break;case 3:storage.magic=0;break;
  case 4:storage.bytes--;break;case 5:storage.account.session[0]++;break;
  case 6:storage.account.generation++;break;case 7:storage.account.snapshot.revision++;break;
  case 8:storage.view.revision++;break;case 9:net.garage.revision++;break;
  case 10:net.garage.deadline=now;break;case 11:net.account.ready=0;break;
  case 12:storage.resume_instance[0]=99;break;case 13:storage.resume_model=1064;break;
  case 14:storage.resume_paint_index=3;break;case 15:storage.resume_paint_kind=2;break;
  case 16:storage.resume_paint_kind=0;break;case 17:storage.resume_paint_index=65536;break;
  case 18:net.garage.cars[0]=net.garage.cars[1];break;case 19:storage.view.deadline=now;break;
  }
  memset(out,0,sizeof(out));check(!hint(342,out)&&!out[0]&&!net.car.allowed&&!sends);
 }
 reset();check(!hint(1064,out));
 /* The old native hint may cross sessions only when freshly published bridge
  * account and inventory establish exact current ownership again. */
 net.account.session[0]=net.garage.session[0]=2;storage.account=net.account;
 check(garage_presentation_set(&storage.view,&net.garage,&net.account,now));check(hint(342,out)&&out[0]==1);
 reset();check(!net_car_tick(now,342)&&sends==1&&net.chosen_model==342&&net.chosen_instance[0]==1);
 check(!net.car.allowed&&net.car.pending&&sent[36]==1); /* Hint never grants use. */
 unsigned char reply[CAR_USE_REPLY]={0};memcpy(reply,"FH6CUP01",8);memcpy(reply+8,net.account.session,16);memcpy(reply+24,net.car.nonce,16);
 auth_put64(reply+40,net.stream);auth_put64(reply+48,14);auth_put32(reply+56,342);reply[60]=2;auth_put32(reply+80,1);
 check(!car_use_receive(&net.car,net.account.session,reply,sizeof(reply),now)&&!net.car.allowed);
 reply[60]=1;check(car_use_receive(&net.car,net.account.session,reply,sizeof(reply),now)&&car_use_allowed(&net.car,net.stream,342,now));
 /* Explicit GetInCar commit wins over a different resume copy. */
 reset();storage.committed=(GarageSelectionCommit){.serial=1,.generation=5,.revision=14,.model=342};
 storage.committed.session[0]=1;storage.committed.instance[0]=2;
 check(!net_car_tick(now,342)&&sends==1&&net.chosen_instance[0]==2&&sent[36]==2);
 /* An earlier explicit choice also wins when there is no new commit. */
 reset();net.chosen_model=342;net.chosen_instance[0]=2;
 check(!net_car_tick(now,342)&&sent[36]==2&&net.chosen_instance[0]==2);
 CloseHandle(garage_host.mutex);
 puts("resume hint: fresh exact ownership/paint, physical model, session/revision/TTL rejection, explicit-choice priority and fresh server ACK required PASS");fflush(NULL);ExitProcess(0);
}
