/* Host-side UDP only. Received data never supplies pointers or native calls. */
#include "motion/pose_wire.h"
#include "session/session_wire.h"
#include "session/auth_wire.h"
#include "accounts/account_wire.h"
#include "accounts/car_wire.h"
#include "accounts/garage_wire.h"
#include "accounts/account_host.h"
#include "accounts/garage_host.h"
#include "accounts/purchase_host.h"
#include "accounts/purchase_journal.h"
static void net_server_control_receive(const void *,unsigned);
static void net_aux_receive(const NetAux *,int);
static void net_aux_tick(HANDLE,const Player *);
static struct {
    SOCKET socket; unsigned char room[16]; uint32_t peer;
    AuthSession auth;AuthRenewal renewal;BOOL auth_required,authenticated,auth_expired,wsa_started;
    uint64_t server_epoch;ULONGLONG server_seen,auth_started;
    AccountView account;unsigned char account_nonce[16];ULONGLONG account_sent;
    uint64_t account_counter;BOOL account_pending;
    CarUse car;ULONGLONG car_sent;uint64_t car_counter;
    uint32_t chosen_model;unsigned char chosen_instance[16];
    BOOL car_blocked;
    GarageView garage;BOOL garage_supported;ULONGLONG garage_sent;uint64_t garage_counter;
    PurchaseQuote purchase_quote;PurchaseIntent purchase_intent;PurchaseJournal purchase_journal;
    BOOL purchase_supported,purchase_native_seen,paint_supported;
    uint64_t purchase_counter,purchase_submit,purchase_quote_sent,purchase_buy_sent;
    uint32_t purchase_error,purchase_phase,purchase_phase_error,purchase_phase_model;
    BOOL purchase_phase_logged;
    unsigned char purchase_server[32];
    uint64_t stream,sequence,last_sequence,remote_stream;
    DWORD remote_peer; ULONGLONG sent,seen,unavailable_sent; BOOL active,local_available,local_announced;
    NetWheels remote_wheels;
    NetEngine remote_engine;uint64_t remote_engine_at;
    NetPose remote;uint64_t remote_sampled_us,qpc_frequency;
    PoseBuffer poses;uint64_t received,batched,timed,engine_sent,engine_received;
} net={.socket=INVALID_SOCKET};
static void net_account_begin(const unsigned char id[16],const unsigned char key[32],const unsigned char room[16])
{
    unsigned char capability[32],player[32];char account[65]={0};
    static const char hex[]="0123456789abcdef";
    account_credentials(id,key,room,capability,player);
    for(unsigned i=0;i<32;i++) { account[2*i]=hex[player[i]>>4];account[2*i+1]=hex[player[i]&15]; }
    account_view_begin(&net.account,net.auth.session,room,account);
    garage_view_begin(&net.garage,net.auth.session);
    net.chosen_model=0;memset(net.chosen_instance,0,sizeof(net.chosen_instance));
    auth_erase(capability,sizeof(capability));auth_erase(player,sizeof(player));
    net.account_sent=0;net.account_pending=FALSE;
}
#define NET_AUTH_ACCOUNT_READY(id,key,room) net_account_begin(id,key,room)
#define NET_AUTH_CAPABILITIES_READY(selected) (net.car.supported=((selected)&AUTH_CAP_OWNED_CARS)!=0,net.garage_supported=((selected)&AUTH_CAP_GARAGE)!=0,net.purchase_supported=((selected)&AUTH_CAP_PURCHASE)!=0,net.paint_supported=((selected)&AUTH_CAP_PAINT)!=0,garage_view_paint(&net.garage,net.paint_supported))
#include "session/auth_transport.h"
#undef NET_AUTH_ACCOUNT_READY
#undef NET_AUTH_CAPABILITIES_READY
static void net_garage_tick(uint64_t now)
{
    if(!net.authenticated || !net.garage_supported || !net.garage.active || net.auth_expired ||
       (net.garage_sent && now-net.garage_sent<250))return;
    garage_view_paint(&net.garage,net.paint_supported);
    unsigned char request[GARAGE_REQUEST_BYTES],nonce[16];
    if(net.garage.pending)memcpy(nonce,net.garage.nonce,16);
    else {
        if(net.garage_counter==UINT64_MAX) { garage_view_leave(&net.garage);return; }
        static const unsigned char label[]="FH6-garage-v1";
        unsigned char message[sizeof(label)-1+32],digest[32];unsigned at=sizeof(label)-1;
        memcpy(message,label,at);memcpy(message+at,net.auth.session,16);
        auth_put64(message+at+16,++net.garage_counter);auth_put64(message+at+24,now);
        auth_hmac(net.auth.tx_key,32,message,sizeof(message),digest);memcpy(nonce,digest,16);auth_erase(digest,sizeof(digest));
    }
    if(garage_wire_request(&net.garage,nonce,request))net_send(request,sizeof(request));
    net.garage_sent=now;
}
static BOOL net_car_tick(uint64_t now,uint32_t model)
{
    if(!net.authenticated || !net.car.supported)return TRUE;
    uint32_t selected_model=0;unsigned char selected_instance[16]={0},chosen[16]={0};
    if(garage_host_selection(&net.account,&net.garage,now,&selected_model,selected_instance)) {
        net.chosen_model=selected_model;memcpy(net.chosen_instance,selected_instance,16);
        puts("NETWORK_GARAGE_SELECTION native_commit=yes exact_instance=yes");fflush(NULL);
    } else if(!net.chosen_model && garage_host_resume_selection(&net.account,&net.garage,model,now,selected_instance)) {
        net.chosen_model=model;memcpy(net.chosen_instance,selected_instance,16);
        puts("NETWORK_GARAGE_SELECTION native_resume_hint=yes server_grant_required=yes");fflush(NULL);
    }
    if(garage_host_delivery_blocked(&net.account,now,model))return FALSE;
    if(net.chosen_model==model)memcpy(chosen,net.chosen_instance,16);
    if(net.car.model!=model || net.car.stream!=net.stream || !auth_equal(net.car.chosen,chosen,16) ||
       !net.car_sent || now-net.car_sent>=500) {
        if(net.car_counter==UINT64_MAX)return FALSE;
        unsigned char message[46],digest[32],request[CAR_USE_REQUEST];
        memcpy(message,"FH6-car-use-v1",14);memcpy(message+14,net.auth.session,16);
        auth_put64(message+30,++net.car_counter);auth_put64(message+38,now);
        auth_hmac(net.auth.tx_key,32,message,sizeof(message),digest);
        if(car_use_request_instance(&net.car,net.stream,model,digest,chosen,request))net_send(request,sizeof(request));
        auth_erase(digest,sizeof(digest));net.car_sent=now;
    }
    return car_use_allowed(&net.car,net.stream,model,now);
}
static void net_account_tick(ULONGLONG now)
{
    if(!net.authenticated || !net.account.active || net.auth_expired ||
       (net.account_sent && now-net.account_sent<500))return;
    if(!net.account_pending) {
        if(net.account_counter==UINT64_MAX) { account_view_leave(&net.account);return; }
        unsigned char message[32],digest[32];memcpy(message,net.auth.session,16);
        auth_put64(message+16,++net.account_counter);auth_put64(message+24,now);
        auth_hmac(net.auth.tx_key,32,message,sizeof(message),digest);
        memcpy(net.account_nonce,digest,16);auth_erase(digest,sizeof(digest));
        if(!auth_nonzero(net.account_nonce,16))return;
        net.account_pending=TRUE;
    }
    unsigned char request[ACCOUNT_REQUEST_BYTES];account_wire_request(request,net.account_nonce);
    net_send(request,sizeof(request));net.account_sent=now;
}
static int net_purchase_id(const char *label,unsigned char out[16],uint64_t now)
{
    if(net.purchase_counter==UINT64_MAX)return 0;
    unsigned length=(unsigned)strlen(label);if(length>32)return 0;
    unsigned char message[64]={0},digest[32];
    memcpy(message,label,length);memcpy(message+32,net.auth.session,16);
    auth_put64(message+48,++net.purchase_counter);auth_put64(message+56,now);
    auth_hmac(net.auth.tx_key,32,message,sizeof(message),digest);memcpy(out,digest,16);
    auth_erase(digest,sizeof(digest));auth_erase(message,sizeof(message));return auth_nonzero(out,16);
}
static int net_purchase_open_journal(void)
{
    if(net.purchase_journal.opened)return !net.purchase_journal.failed;
    if(net.purchase_error)return 0;
    static const WCHAR suffix[]=L"\\FH6MP-Purchases";
    WCHAR root[PURCHASE_JOURNAL_PATH];DWORD length=GetEnvironmentVariableW(L"LOCALAPPDATA",root,PURCHASE_JOURNAL_PATH);
    if(!length || length+sizeof(suffix)/sizeof(*suffix)>PURCHASE_JOURNAL_PATH) { net.purchase_error=ERROR_BAD_PATHNAME;return 0; }
    memcpy(root+length,suffix,sizeof(suffix));
    if(!purchase_journal_open(&net.purchase_journal,root,net.purchase_server,net.account.account)) {
        net.purchase_error=ERROR_OPEN_FAILED;return 0;
    }
    if(net.purchase_journal.pending && !purchase_intent_load_bytes(&net.purchase_intent,net.purchase_journal.request,net.purchase_journal.request_bytes)) {
        net.purchase_error=ERROR_INVALID_DATA;return 0;
    }
    if(net.purchase_journal.pending && net.purchase_journal.request_bytes==PURCHASE_BUY_PAINT_REQUEST && !net.paint_supported) {
        net.purchase_error=ERROR_NOT_SUPPORTED;return 0;
    }
    if(net.purchase_intent.active) { puts("PURCHASE_SERVER pending=restored retry=same-request");fflush(NULL); }
    return 1;
}
static void net_purchase_quote_tick(uint32_t model,uint64_t now)
{
    PurchaseQuote *quote=&net.purchase_quote;
    if(!model || (net.purchase_quote_sent && now-net.purchase_quote_sent<500))return;
    unsigned char request[PURCHASE_QUOTE_REQUEST];
    if(quote->pending) {
        /* Exact nonce/model retry; no fresh nonce while this read is pending. */
        memcpy(request,"FH6PCQ01",8);memcpy(request+8,quote->nonce,16);auth_put32(request+24,quote->model);
        net_send(request,sizeof(request));net.purchase_quote_sent=now;
    } else if(!net.purchase_quote_sent || quote->model!=model ||
              !purchase_quote_current(quote,&net.account,now) || now-net.purchase_quote_sent>=1000) {
        unsigned char nonce[16];
        if(net_purchase_id("FH6-purchase-quote-v1",nonce,now) &&
           purchase_quote_request(quote,&net.account,model,nonce,request)) {
            net_send(request,sizeof(request));net.purchase_quote_sent=now;
        }
    }
}
static int net_purchase_consented(const PurchaseNativeInput *input,uint64_t now)
{
    const PurchaseQuote *a=&input->consent,*b=&net.purchase_quote;
    return purchase_paint_valid(&input->paint) && (!input->paint.kind || net.paint_supported) &&
        input->model==a->model && a->model==b->model && a->price==b->price &&
        a->catalog_version==b->catalog_version && a->revision==b->revision &&
        auth_equal(a->server,b->server,32) && auth_equal(b->server,net.purchase_server,32) &&
        a->ticket.generation==b->ticket.generation && a->ticket.revision==b->ticket.revision &&
        auth_equal(a->ticket.session,b->ticket.session,16) &&
        purchase_quote_current(a,&net.account,now) && purchase_quote_current(b,&net.account,now);
}
static int net_purchase_visible(uint64_t now)
{
    const PurchaseIntent *intent=&net.purchase_intent;
    AccountViewTicket ticket=account_view_ticket(&net.account);
    if(!account_view_current(&net.account,&ticket,now) ||
       !garage_view_current(&net.garage,net.auth.session,now) ||
       net.account.snapshot.revision<intent->committed_revision ||
       net.garage.revision!=net.account.snapshot.revision)return 0;
    PurchasePaint paint=purchase_intent_paint(intent);
    for(unsigned i=0;i<net.garage.count;i++)if(net.garage.cars[i].model==auth_u32(intent->request+40) &&
        auth_equal(net.garage.cars[i].id,intent->instance,16) &&
        (intent->request_bytes!=PURCHASE_BUY_PAINT_REQUEST ||
         (net.garage.cars[i].paint_kind==paint.kind && net.garage.cars[i].paint_index==paint.index)))return 1;
    return 0;
}
static void net_purchase_publish(const PurchaseQuote *quote,const PurchaseIntent *intent,uint32_t phase,uint32_t error)
{
    uint32_t model=intent->active ? auth_u32(intent->request+40):quote->model;
    if(!net.purchase_phase_logged || net.purchase_phase!=phase ||
       net.purchase_phase_error!=error || net.purchase_phase_model!=model) {
        printf("PURCHASE_PHASE phase=%u error=%u model=%u revision=%llu pending=%u\n",
               phase,error,model,intent->committed_revision,net.purchase_journal.pending);fflush(NULL);
        net.purchase_phase=phase;net.purchase_phase_error=error;net.purchase_phase_model=model;
        net.purchase_phase_logged=TRUE;
    }
    purchase_host_publish(quote,intent,phase,error,net.purchase_submit,net.paint_supported);
}
static void net_purchase_tick(DWORD pid,uint64_t now)
{
    PurchaseNativeInput native={0};
    BOOL supported=net.purchase_supported && net.garage_supported && !net.auth_expired;
    BOOL observed=purchase_host_poll(pid,&net.account,supported,&native);
    if(!net.authenticated || !supported || !net.account.active)return;
    if(!observed && !net.purchase_journal.opened)return;
    /* Namespace/persistence failures are latched for this connection. A new
     * native confirmation must not clear them by creating another intent. */
    if(net.purchase_error && net.purchase_error!=409) {
        net_purchase_publish(&net.purchase_quote,&net.purchase_intent,
                              PURCHASE_UNAVAILABLE,net.purchase_error);return;
    }
    if(observed && !net.purchase_native_seen) {
        net.purchase_submit=native.submit;net.purchase_native_seen=TRUE;
    }
    if(!auth_nonzero(net.purchase_server,32)) {
        /* Learn the authenticated server's PERSISTENT ledger identity before
         * opening a journal or accepting any new confirmation. Model1 is a
         * read-only bootstrap when no buy page is selected; a403 quote still
         * carries the namespace and can recover an older unresolved intent. */
        if(observed) {
            if(native.submit>net.purchase_submit)net.purchase_submit=native.submit;
            net_purchase_quote_tick(native.model ? native.model:1,now);
        }
        net_purchase_publish(&net.purchase_quote,&net.purchase_intent,
            net.purchase_quote.status==503 ? PURCHASE_UNAVAILABLE:PURCHASE_QUOTING,
            net.purchase_quote.status==503 ? 503:0);
        return;
    }
    if(!net_purchase_open_journal()) {
        net_purchase_publish(&net.purchase_quote,&net.purchase_intent,PURCHASE_UNAVAILABLE,
                              net.purchase_error ? net.purchase_error:ERROR_WRITE_FAULT);return;
    }
    PurchaseIntent *intent=&net.purchase_intent;PurchaseQuote *quote=&net.purchase_quote;
    if(observed && native.submit>net.purchase_submit) {
        /* Consume every serial once, including rejected/pending attempts. A
         * click cannot become authorized later merely because a quote refreshes. */
        net.purchase_submit=native.submit;
        if(!intent->active || (intent->received && !net.purchase_journal.pending)) {
            if(!net_purchase_consented(&native,now)) {
                net.purchase_error=409;
            } else {
                unsigned char request[16];PurchaseIntent prepared={0};
                if(!net_purchase_id("FH6-purchase-intent-v1",request,now) ||
                   !(net.paint_supported ? purchase_intent_begin_paint(&prepared,&native.consent,&net.account,request,now,&native.paint):
                     purchase_intent_begin(&prepared,&native.consent,&net.account,request,now))) {
                    net.purchase_error=409;
                } else if(!purchase_journal_store_bytes(&net.purchase_journal,prepared.request,prepared.request_bytes)) {
                    /* Ambiguous durable writes block ALL new IDs until reopen. */
                    net.purchase_error=ERROR_WRITE_FAULT;
                } else {
                    *intent=prepared;net.purchase_buy_sent=0;net.purchase_error=0;
                    printf("PURCHASE_SERVER pending=yes model=%u revision=%llu paint_kind=%u paint_index=%u bytes=%u\n",auth_u32(intent->request+40),auth_u64(intent->request+24),native.paint.kind,native.paint.index,intent->request_bytes);fflush(NULL);
                }
            }
        }
    }
    if(intent->active && intent->received && net.purchase_journal.pending &&
       (intent->status || net_purchase_visible(now))) {
        if(!purchase_journal_complete_bytes(&net.purchase_journal,intent->request,intent->request_bytes))net.purchase_error=ERROR_WRITE_FAULT;
    }
    if(net.purchase_journal.failed || (net.purchase_error && net.purchase_error!=409)) {
        net_purchase_publish(quote,intent,PURCHASE_UNAVAILABLE,net.purchase_error ? net.purchase_error:ERROR_WRITE_FAULT);return;
    }
    if(intent->active && !intent->received) {
        if(!net.purchase_buy_sent || now-net.purchase_buy_sent>=500) {
            net_send(intent->request,intent->request_bytes);net.purchase_buy_sent=now;
        }
        net_purchase_publish(quote,intent,PURCHASE_PENDING,intent->status);return;
    }
    if(intent->active && intent->received && !intent->status && net.purchase_journal.pending) {
        net_purchase_publish(quote,intent,PURCHASE_PENDING,0);return;
    }
    if(observed && intent->active && intent->received && !net.purchase_journal.pending &&
       native.model!=auth_u32(intent->request+40)) {
        memset(intent,0,sizeof(*intent));net.purchase_error=0;
    }
    AccountViewTicket ticket=account_view_ticket(&net.account);
    BOOL current=account_view_current(&net.account,&ticket,now);
    if(observed && !native.model) { memset(quote,0,sizeof(*quote));net.purchase_quote_sent=0; }
    else if(observed && current && native.model)net_purchase_quote_tick(native.model,now);
    uint32_t phase=PURCHASE_IDLE,error=0;
    if(net.purchase_error==409) { phase=PURCHASE_REFUSED;error=409; }
    else if(intent->active && intent->received) {
        phase=intent->status ? PURCHASE_REFUSED:PURCHASE_COMMITTED;error=intent->status;
    } else if(!current) { phase=PURCHASE_UNAVAILABLE;error=503; }
    else if(purchase_quote_current(quote,&net.account,now))phase=PURCHASE_READY;
    else if(quote->pending)phase=PURCHASE_QUOTING;
    else if(quote->status) { phase=quote->status==503 ? PURCHASE_UNAVAILABLE:PURCHASE_REFUSED;error=quote->status; }
    net_purchase_publish(quote,intent,phase,error);
}
static void net_close(void);
static BOOL net_valid(const NetPose *p)
{ return p->peer!=net.peer && pose_wire_valid(p,net.room); }
static BOOL net_open(void)
{
    char room[40]={0},ip[64]={0},port[16]={0},peer[16]={0},required[8]={0};
    DWORD auth_length=GetEnvironmentVariableA("FH6MP_AUTH_REQUIRED",required,sizeof(required));
    if(auth_length && (auth_length!=1 || required[0]!='1')) { puts("NETWORK_AUTH_REFUSED=invalid-mode");return FALSE; }
    net.auth_required=auth_length==1;
    DWORD ip_length=GetEnvironmentVariableA("FH6MP_RELAY_IP",ip,sizeof(ip));
    DWORD port_length=GetEnvironmentVariableA("FH6MP_RELAY_PORT",port,sizeof(port));
    if(!ip_length || ip_length>=sizeof(ip) || !port_length || port_length>=sizeof(port))return FALSE;
    if(!net.auth_required) {
        DWORD peer_length=GetEnvironmentVariableA("FH6MP_PEER_ID",peer,sizeof(peer));
        if(GetEnvironmentVariableA("FH6MP_ROOM",room,sizeof(room))!=32 || !peer_length || peer_length>=sizeof(peer) || !pose_room_parse(room,net.room))return FALSE;
    }
    char *end=NULL;unsigned long nport=strtoul(port,&end,10);
    if(!nport || nport>65535 || !end || *end)return FALSE;
    if(!net.auth_required) { unsigned long id=strtoul(peer,&end,10);if(!id || id>UINT32_MAX || !end || *end)return FALSE;net.peer=(uint32_t)id; }
    WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data))return FALSE;net.wsa_started=TRUE;
    net.socket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((unsigned short)nport);
    address.sin_addr.s_addr=inet_addr(ip);u_long nonblocking=1;
    if(net.socket==INVALID_SOCKET || address.sin_addr.s_addr==INADDR_NONE ||
       connect(net.socket,(struct sockaddr *)&address,sizeof(address)) || ioctlsocket(net.socket,FIONBIO,&nonblocking))goto failed;
    LARGE_INTEGER qpc_frequency;QueryPerformanceFrequency(&qpc_frequency);
    if(qpc_frequency.QuadPart<=0 || qpc_frequency.QuadPart>1000000000000LL)goto failed;
    net.qpc_frequency=(uint64_t)qpc_frequency.QuadPart;
    net.stream=air_read_tsc()^((uint64_t)GetCurrentProcessId()<<32);if(!net.stream)net.stream=1;
    if(net.auth_required && !net_authenticate())goto failed;
    printf("NETWORK_READY peer=%u relay=%s:%lu wire_bytes=%u authenticated=%s\n",net.peer,ip,nport,(unsigned)sizeof(NetPosePacket),net.authenticated ? "yes":"no");fflush(NULL);return TRUE;
failed:
    net_close();return FALSE;
}
static BOOL net_local(HANDLE process,const Player *expected,NetPose *pose,NetEngine *engine,NetWheels *wheels)
{
    Player p;ULONG_PTR info=0;
    if(!find_player(process,expected->base,&p) ||
       !read_exact(process,p.physics-0x570+0x80,pose->basis,48) ||
       !read_pointer(process,p.owner+0x2e0,&info) || !read_exact(process,info,&pose->car_id,4))return FALSE;
    if(engine) {
        float angular_rpm=0;unsigned char running=0;
        memset(engine,0,sizeof(*engine));
        if(read_exact(process,p.physics+0x1b0,&angular_rpm,4) &&
           read_exact(process,p.owner+0x9278,&running,1))
            *engine=(NetEngine){.magic={'E','N','G','1'},.rpm=angular_rpm*9.54929658551372f,.running=running};
    }
    if(wheels) {
        memset(wheels,0,sizeof(*wheels));uint32_t count=0;
        BOOL valid=read_exact(process,p.physics+0x6810,&count,4) && count==4 &&
            read_exact(process,p.physics+0x21a8,&wheels->steering,4);
        for(unsigned i=0;valid && i<4;i++)valid=read_exact(process,p.physics+0x253c+i*0xac0,&wheels->phase[i],4) && read_exact(process,p.physics+0x2540+i*0xac0,&wheels->speed[i],4);
        if(valid)memcpy(wheels->magic,"WHE1",4);
    }
    if(!same_player(process,&p))return FALSE;
    memcpy(pose->position,p.position,12);
    pose->basis[3]=pose->basis[7]=pose->basis[11]=0;return TRUE;
}
static BOOL net_poll(HANDLE process,const Player *player)
{
    if(net.authenticated && !net_server_live())return FALSE;
    ULONGLONG now=GetTickCount64();
    if(net.authenticated)net_auth_renew_tick();
    net_account_tick(now);
    net_garage_tick(now);
    if(net.authenticated) {
        account_host_publish(GetProcessId(process),&net.account);
        garage_host_publish(GetProcessId(process),&net.account,&net.garage,net.garage_supported && !net.auth_expired);
        net_purchase_tick(GetProcessId(process),now);
    }
    if(now-net.sent>=50) {
        NetPose local={.kind=1,.peer=net.peer,.stream=net.stream,.sequence=++net.sequence};
        memcpy(local.magic,"FH6POSE1",8);memcpy(local.room,net.room,16);
        NetEngine local_engine={0};NetWheels local_wheels={0};
        BOOL available=net_local(process,player,&local,&local_engine,&local_wheels);
        BOOL sampled=available;
        if(available && !net_car_tick(now,local.car_id)) {
            if(!net.car_blocked) { puts("NETWORK_CAR_WAITING server_check=pending");fflush(NULL); }
            net.car_blocked=TRUE;available=FALSE;
        } else if(available && net.car_blocked) {
            if(net.car.enforced)puts("NETWORK_CAR_AUTHORIZED server_owned_instance=yes");
            else puts("NETWORK_CAR_READY enforced=0");
            fflush(NULL);net.car_blocked=FALSE;
        }
        if(net.authenticated)garage_host_active_car(&net.account,&net.car,net.stream,sampled ? local.car_id:0,now);
        if(available) {
            if(!net.local_available) { puts("NETWORK_LOCAL_READY");fflush(NULL); }
            net.local_available=TRUE;net.local_announced=TRUE;net.unavailable_sent=0;
            LARGE_INTEGER stamp;QueryPerformanceCounter(&stamp);
            uint64_t sampled=(uint64_t)stamp.QuadPart/net.qpc_frequency*1000000+
                ((uint64_t)stamp.QuadPart%net.qpc_frequency)*1000000/net.qpc_frequency;
            NetPosePacket packet={.pose=local,.sampled_us=sampled};
            packet.engine=local_engine;packet.wheels=local_wheels;
            if(!engine_wire_valid(&packet.engine)) {
                /* Preserve pose delivery if engine sampling is temporarily unavailable. */
                net_send(&packet,sizeof(NetPoseTimed));
            } else {
                unsigned bytes=wheels_wire_valid(&packet.wheels) ? sizeof(packet):sizeof(NetPoseEngine);
                if(net_send(&packet,bytes)==(int)bytes)++net.engine_sent;
            }
        } else {
            if(net.local_available) { puts("NETWORK_LOCAL_UNAVAILABLE waiting=yes");fflush(NULL); }
            net.local_available=FALSE;
            if(net.local_announced || (net.authenticated && (!net.unavailable_sent || now-net.unavailable_sent>=1000))) {
                /* A failed native read may have partly populated local. Never
                 * transmit those fields. Authenticated LEAVE binds the session
                 * stream and keeps loading clients alive without creating a car. */
                local=(NetPose){.kind=2,.peer=net.peer,.stream=net.stream,.sequence=local.sequence};
                memcpy(local.magic,"FH6POSE1",8);memcpy(local.room,net.room,16);
                local.basis[0]=local.basis[5]=local.basis[10]=1;
                net_send(&local,sizeof(local));net.local_announced=FALSE;net.unavailable_sent=now;
            }
        }
        net.sent=net.sent && now-net.sent<100 ? net.sent+50:now;
    }
    unsigned accepted=0;BOOL legacy_pending=FALSE;
    for(unsigned i=0;i<64;i++) {
        unsigned char envelope[AUTH_MAX_PACKET],decoded[AUTH_MAX_PAYLOAD];
        int got=recv(net.socket,(char *)envelope,sizeof(envelope),0);
        if(got==SOCKET_ERROR)break;
        const unsigned char *raw=envelope;
        if(net.authenticated) {
            unsigned size=auth_unwrap(&net.auth,envelope,(unsigned)got,decoded);if(!size)continue;
            raw=decoded;got=(int)size;net.server_seen=now;
            if(got>=8 && !memcmp(raw,"FH6PCV01",8)) {
                if(purchase_quote_receive(&net.purchase_quote,&net.account,raw,(unsigned)got,now)) {
                    BOOL identity_ok=TRUE;
                    if(auth_nonzero(net.purchase_quote.server,32)) {
                        if(auth_nonzero(net.purchase_server,32) &&
                           !auth_equal(net.purchase_server,net.purchase_quote.server,32)) {
                            net.purchase_error=ERROR_INVALID_DATA;identity_ok=FALSE;
                        } else memcpy(net.purchase_server,net.purchase_quote.server,32);
                    }
                    if(identity_ok && !net.purchase_quote.status) {
                        /* A new authoritative quote permits a NEW confirmation,
                         * never automatic resubmission of the rejected serial. */
                        if(net.purchase_error==409)net.purchase_error=0;
                        if(net.purchase_intent.active && net.purchase_intent.received &&
                           net.purchase_intent.status && !net.purchase_journal.pending)
                            memset(&net.purchase_intent,0,sizeof(net.purchase_intent));
                    }
                    printf("PURCHASE_QUOTE status=%u model=%u price=%u version=%llu revision=%llu\n",
                           net.purchase_quote.status,net.purchase_quote.model,net.purchase_quote.price,
                           net.purchase_quote.catalog_version,net.purchase_quote.revision);fflush(NULL);
                }
                continue;
            }
            if(got>=8 && !memcmp(raw,"FH6PBV01",8)) {
                if(purchase_intent_receive(&net.purchase_intent,net.auth.session,raw,(unsigned)got)) {
                    printf("PURCHASE_RECEIPT status=%u model=%u revision=%llu credits=%u\n",
                           net.purchase_intent.status,auth_u32(net.purchase_intent.request+40),
                           net.purchase_intent.committed_revision,net.purchase_intent.credits);fflush(NULL);
                    if(net.purchase_intent.received && !net.purchase_intent.status) {
                        /* Receipt is not a UI snapshot. Fetch a coherent current
                         * account/inventory before reporting native completion. */
                        net.account_pending=FALSE;net.account_sent=0;
                        garage_view_begin(&net.garage,net.auth.session);net.garage_sent=0;
                    }
                }
                continue;
            }
            if(got>=8 && (!memcmp(raw,"FH6GIV01",8) || !memcmp(raw,"FH6GIV02",8))) {
                unsigned valid=net.garage.valid,status=net.garage.status;uint64_t revision=net.garage.revision;
                if(garage_wire_receive(&net.garage,raw,(unsigned)got,now) &&
                   (status!=net.garage.status || (net.garage.valid && (!valid || revision!=net.garage.revision)))) {
                    printf("GARAGE_SERVER status=%u revision=%llu instances=%u complete=%s\n",net.garage.status,
                        net.garage.revision,net.garage.count,net.garage.valid ? "yes":"no");fflush(NULL);
                }
                continue;
            }
            if(got>=8 && !memcmp(raw,"FH6CUP01",8)) {
                unsigned prior=net.car.status,known=net.car.deadline!=0;
                if(car_use_receive(&net.car,net.auth.session,raw,(unsigned)got,now) &&
                   (!known || prior!=net.car.status)) {
                    printf("NETWORK_CAR_POLICY enforced=%u status=%u model=%u\n",net.car.enforced,net.car.status,net.car.model);fflush(NULL);
                }
                continue;
            }
            if(got>=8 && !memcmp(raw,"FH6ACV01",8)) {
                AccountSnapshot snapshot;
                if(net.account_pending && account_wire_read(&snapshot,raw,(unsigned)got,net.auth.session,net.account_nonce) &&
                   account_view_offer(&net.account,net.account.generation,net.auth.session,&snapshot,now))
                    net.account_pending=FALSE;
                continue;
            }
            if(got>=8 && !memcmp(raw,"FH6RNO02",8)) {
                if(auth_renewal_receive(&net.renewal,now,raw,(unsigned)got)) {
                    puts("NETWORK_AUTH_RENEWED native_session=preserved");fflush(NULL);
                }
                continue;
            }
            if(got>=8 && !memcmp(raw,"FH6CTL02",8)) { net_server_control_receive(raw,(unsigned)got);continue; }
        }
        if(got>=52 && got<=(int)sizeof(NetAux) && !memcmp(raw,"FH6AUX01",8)) {
            NetAux auxiliary;memset(&auxiliary,0,sizeof(auxiliary));memcpy(&auxiliary,raw,got);
            if(aux_valid(&auxiliary,got,net.room))net_aux_receive(&auxiliary,got);
            continue;
        }
        NetPosePacket packet;if(!pose_packet_read(raw,got,net.room,&packet) || !net_valid(&packet.pose))continue;
        NetPose p=packet.pose;
        if(net.remote_stream==p.stream && net.remote_peer==p.peer && p.sequence<=net.last_sequence)continue;
        if(net.active && (net.remote_stream!=p.stream || net.remote_peer!=p.peer))continue;
        net.remote_stream=p.stream;net.remote_peer=p.peer;net.last_sequence=p.sequence;
        net.remote_wheels=packet.wheels;net.remote_engine=packet.engine;
        net.remote_engine_at=engine_wire_valid(&packet.engine) ? air_read_tsc():0;
        if(net.remote_engine_at)++net.engine_received;
        net.remote=p;net.remote_sampled_us=packet.sampled_us;net.seen=now;++net.received;++accepted;
        if(p.kind==1 && packet.sampled_us && net.poses.frequency) {
            if(pose_buffer_push_timed(&net.poses,air_read_tsc(),packet.sampled_us,p.position,p.basis))++net.timed;
            legacy_pending=FALSE;
        } else if(p.kind==1 && !packet.sampled_us)legacy_pending=TRUE;
        if(p.kind==2) { net.active=FALSE;puts("NETWORK_PEER_LEFT");fflush(NULL); }
        else { if(!net.active) { printf("NETWORK_PEER_JOINED peer=%u car_id=%u\n",p.peer,p.car_id);fflush(NULL); } net.active=TRUE; }
    }
    if(legacy_pending && net.active && net.poses.frequency)
        pose_buffer_push_timed(&net.poses,air_read_tsc(),0,net.remote.position,net.remote.basis);
    if(accepted>1)net.batched+=accepted-1;
    if(net.active && now-net.seen>3000) { net.active=FALSE;puts("NETWORK_PEER_TIMEOUT");fflush(NULL); }
    net_aux_tick(process,player);return TRUE;
}
static unsigned net_retire_presentations(void)
{
    /* Polling has stopped. Publish both revocations before trainer/world/chat
     * waits can age a still-active account or inventory beyond its TTL. */
    account_view_leave(&net.account);net.account_pending=FALSE;auth_erase(net.account_nonce,sizeof(net.account_nonce));
    BOOL account=account_host_retire(),garage=garage_host_retire(),purchase=purchase_host_retire();
    return (account ? 1u:0u)|(garage ? 2u:0u)|(purchase ? 4u:0u);
}
static void net_close(void)
{
    /* Also covers failed-open paths and retries an initially busy mutex before
     * the existing cooperative close/wait sequence. */
    net_retire_presentations();
    purchase_host_close();garage_host_close();account_host_close();purchase_journal_close(&net.purchase_journal);
    printf("NETWORK_ENGINE_PACKETS sent=%llu received=%llu\n",net.engine_sent,net.engine_received);fflush(NULL);
    if(net.socket!=INVALID_SOCKET) {
        if(net.authenticated)net_send("FH6BYE02",8);
        else if(!net.auth_required && net.peer && net.stream) {
            NetPose bye={.kind=2,.peer=net.peer,.stream=net.stream,.sequence=++net.sequence};
            memcpy(bye.magic,"FH6POSE1",8);memcpy(bye.room,net.room,16);
            bye.basis[0]=bye.basis[5]=bye.basis[10]=1;net_send(&bye,sizeof(bye));
        }
        closesocket(net.socket);net.socket=INVALID_SOCKET;
    }
    if(net.wsa_started) { WSACleanup();net.wsa_started=FALSE; }
    net.authenticated=FALSE;auth_erase(&net.auth,sizeof(net.auth));auth_erase(&net.renewal,sizeof(net.renewal));
    auth_erase(&net.car,sizeof(net.car));net.car_sent=0;net.car_counter=0;net.car_blocked=FALSE;
    net.chosen_model=0;auth_erase(net.chosen_instance,sizeof(net.chosen_instance));
    garage_view_leave(&net.garage);net.garage_supported=FALSE;net.garage_sent=0;net.garage_counter=0;
    memset(&net.purchase_quote,0,sizeof(net.purchase_quote));memset(&net.purchase_intent,0,sizeof(net.purchase_intent));
    net.purchase_supported=net.purchase_native_seen=net.paint_supported=FALSE;net.purchase_counter=net.purchase_submit=0;
    net.purchase_quote_sent=net.purchase_buy_sent=0;net.purchase_error=0;
    net.purchase_phase_logged=FALSE;net.purchase_phase=net.purchase_phase_error=net.purchase_phase_model=0;
    auth_erase(net.purchase_server,sizeof(net.purchase_server));
}
static void net_anchor(HANDLE process,const Player *p)
{
    char path[2048];NetPose local={0};
    if(!GetEnvironmentVariableA("FH6MP_ANCHOR",path,sizeof(path)) || !net_local(process,p,&local,NULL,NULL))return;
    FILE *f=fopen(path,"w");if(!f)return;
    fprintf(f,"{\"car_id\":%u,\"position\":[%.9g,%.9g,%.9g],\"basis\":[",local.car_id,local.position[0],local.position[1],local.position[2]);
    for(unsigned i=0;i<12;i++)fprintf(f,"%s%.9g",i ? ",":"",local.basis[i]);
    fputs("]}\n",f);fclose(f);
}
