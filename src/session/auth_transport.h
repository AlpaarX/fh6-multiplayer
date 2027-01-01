#pragma once
/* Connected UDP admission. All state is local until the server proof is verified. */
static int net_send(const void *data,unsigned bytes)
{
    if(net.socket==INVALID_SOCKET)return SOCKET_ERROR;
    if(!net.authenticated) {
        if(net.auth_required)return SOCKET_ERROR; /* Never downgrade a failed admission. */
        return send(net.socket,(const char *)data,bytes,0);
    }
    unsigned char packet[AUTH_MAX_PACKET];unsigned size=auth_wrap(&net.auth,data,bytes,packet);
    if(!size)return SOCKET_ERROR;
    int sent=send(net.socket,(const char *)packet,size,0);auth_erase(packet,sizeof(packet));
    return sent==(int)size ? (int)bytes:SOCKET_ERROR;
}
static BOOL net_server_live(void)
{
    if(!net.authenticated || net.auth_expired)return FALSE;
    ULONGLONG now=GetTickCount64();
    if(now-net.server_seen>3000 || now>=net.renewal.deadline) {
        net.auth_expired=TRUE;InterlockedExchange(&stop_requested,1);
        puts("NETWORK_AUTH_EXPIRED reconnect_required=yes native_cleanup=requested");fflush(NULL);return FALSE;
    }
    return TRUE;
}
static BOOL net_negotiate_capabilities(const unsigned char nonce[16])
{
    unsigned char request[AUTH_CAP_REQUEST],raw[AUTH_MAX_PACKET],payload[AUTH_MAX_PAYLOAD];
    auth_capabilities_request(request,nonce);
    ULONGLONG start=GetTickCount64(),sent=0;BOOL result=FALSE;
    while(GetTickCount64()-start<3000 && !InterlockedCompareExchange(&stop_requested,0,0)) {
        sp_poll_launcher_stop();
        if(InterlockedCompareExchange(&stop_requested,0,0))break;
        ULONGLONG now=GetTickCount64();
        if(!sent || now-sent>=250) {
            if(net_send(request,sizeof(request))!=(int)sizeof(request))break;sent=now;
        }
        for(unsigned i=0;i<64;i++) {
            int got=recv(net.socket,(char *)raw,sizeof(raw),0);if(got==SOCKET_ERROR)break;
            unsigned size=auth_unwrap(&net.auth,raw,(unsigned)got,payload);if(!size)continue;
            int agreement=auth_capabilities_receive(nonce,payload,size);
            if(agreement<0) { puts("NETWORK_AUTH_REFUSED=server-capabilities-incompatible update_matching_pair=yes");goto done; }
            if(agreement>0) {
#ifdef NET_AUTH_CAPABILITIES_READY
                NET_AUTH_CAPABILITIES_READY(auth_u32(payload+32));
#endif
                net.server_seen=GetTickCount64();result=TRUE;
                puts("NETWORK_CAPABILITIES version=1 world_control=yes authorization_renewal=yes");goto done;
            }
        }
        Sleep(10);
    }
    puts("NETWORK_AUTH_REFUSED=capability-timeout-or-invalid-response update_matching_pair=yes");
done:
    auth_erase(request,sizeof(request));auth_erase(raw,sizeof(raw));auth_erase(payload,sizeof(payload));return result;
}
static BOOL net_authenticate(void)
{
    char identity_text[33]={0},key_text[65]={0};unsigned char id[16]={0},key[32]={0},nonce[16]={0};
    unsigned char hello[AUTH_HELLO]={0},proof[AUTH_PROOF]={0},raw[AUTH_MAX_PACKET];
    BOOL accepted=FALSE,have_proof=FALSE;HCRYPTPROV provider=0;
    if(GetEnvironmentVariableA("FH6MP_AUTH_ID",identity_text,sizeof(identity_text))!=32 ||
       GetEnvironmentVariableA("FH6MP_AUTH_KEY",key_text,sizeof(key_text))!=64 ||
       !auth_hex(identity_text,id,16) || !auth_hex(key_text,key,32) || !auth_nonzero(id,16) || !auth_nonzero(key,32)) {
        puts("NETWORK_AUTH_REFUSED=invalid-player-credentials");goto done;
    }
    if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) || !CryptGenRandom(provider,sizeof(nonce),nonce) || !auth_nonzero(nonce,16)) {
        puts("NETWORK_AUTH_REFUSED=random-source-unavailable");goto done;
    }
    SetEnvironmentVariableA("FH6MP_AUTH_ID",NULL);SetEnvironmentVariableA("FH6MP_AUTH_KEY",NULL);
    auth_hello(hello,id,nonce,expected_digest);
    ULONGLONG start=GetTickCount64(),sent=0;
    while(GetTickCount64()-start<3000 && !InterlockedCompareExchange(&stop_requested,0,0)) {
        sp_poll_launcher_stop();
        if(InterlockedCompareExchange(&stop_requested,0,0))break;
        ULONGLONG now=GetTickCount64();
        if(!sent || now-sent>=250) {
            const unsigned char *request=have_proof ? proof:hello;unsigned size=have_proof ? AUTH_PROOF:AUTH_HELLO;
            if(send(net.socket,(const char *)request,size,0)!=(int)size)break;sent=now;
        }
        for(unsigned i=0;i<64;i++) {
            int got=recv(net.socket,(char *)raw,sizeof(raw),0);if(got==SOCKET_ERROR)break;
            if(got==AUTH_CHALLENGE && auth_proof(proof,hello,raw,got,key)) { have_proof=TRUE;sent=0;continue; }
            if(have_proof && auth_accept(&net.auth,&net.peer,&net.server_epoch,net.room,hello,proof,raw,got,key)) {
                net.server_seen=net.auth_started=GetTickCount64();
                if(!auth_renewal_init(&net.renewal,net.auth_started))goto done;
                net.authenticated=TRUE;
#ifdef NET_AUTH_ACCOUNT_READY
                NET_AUTH_ACCOUNT_READY(id,key,net.room);
#endif
                auth_erase(key,sizeof(key));auth_erase(key_text,sizeof(key_text));
                accepted=net_negotiate_capabilities(nonce);goto done;
            }
        }
        Sleep(10);
    }
    puts("NETWORK_AUTH_REFUSED=admission-timeout-or-invalid-server-proof");
done:
    SetEnvironmentVariableA("FH6MP_AUTH_ID",NULL);SetEnvironmentVariableA("FH6MP_AUTH_KEY",NULL);
    if(provider)CryptReleaseContext(provider,0);
    auth_erase(identity_text,sizeof(identity_text));auth_erase(key_text,sizeof(key_text));auth_erase(key,sizeof(key));auth_erase(id,sizeof(id));auth_erase(nonce,sizeof(nonce));auth_erase(hello,sizeof(hello));auth_erase(proof,sizeof(proof));auth_erase(raw,sizeof(raw));
    if(!accepted) {
        if(net.authenticated)net_send("FH6BYE02",8); /* Release a proved slot; no native resources exist. */
        net.authenticated=FALSE;net.peer=0;net.server_epoch=0;
        auth_erase(net.room,sizeof(net.room));auth_erase(&net.auth,sizeof(net.auth));
        auth_erase(&net.renewal,sizeof(net.renewal));net.server_seen=net.auth_started=0;
    }
    return accepted;
}

/* Nonblocking: at most one secure request per tick. No game/native lifecycle changes. */
static void net_auth_renew_tick(void)
{
    if(!net.authenticated || net.auth_expired)return;
    ULONGLONG now=GetTickCount64();
    if(auth_renewal_due(&net.renewal,now) && (!net.renewal.sent || now-net.renewal.sent>=AUTH_RETRY_MS)) {
        net.renewal.sent=now; /* Throttle nonce-source failures without blocking polling. */
        HCRYPTPROV provider=0;unsigned char nonce[16]={0};
        if(CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) &&
           CryptGenRandom(provider,sizeof(nonce),nonce) && auth_nonzero(nonce,sizeof(nonce)))
            auth_renewal_begin(&net.renewal,now,nonce);
        if(provider)CryptReleaseContext(provider,0);auth_erase(nonce,sizeof(nonce));
    }
    unsigned char packet[AUTH_RENEW_REQUEST];unsigned size=auth_renewal_request(&net.renewal,now,packet);
    if(size)net_send(packet,size);
}
