#pragma once
static BOOL world_network_fixture(void)
{
    WCHAR temp[2048],path[2200],old_config[2200]={0},old_host[8]={0};
    GetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",old_config,2200);GetEnvironmentVariableW(L"FH6MP_IS_HOST",old_host,8);
    if(!GetTempPathW(2048,temp) || !GetTempFileNameW(temp,L"FHW",0,path))return FALSE;
    typeof(net) saved_net=net;typeof(world_net) saved_world=world_net;typeof(session_net) saved_session=session_net;
    BOOL saved_route=sp_module_route;sp_module_route=FALSE;
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",path);SetEnvironmentVariableW(L"FH6MP_IS_HOST",L"1");
    memset(&net,0,sizeof(net));net.socket=INVALID_SOCKET;net.peer=1;net.stream=100;net.remote_peer=2;net.remote_stream=200;net.active=TRUE;
    memset(&world_net,0,sizeof(world_net));
    BOOL ok=WritePrivateProfileStringW(L"server",L"disable_npcs",L"1",path);
    world_network_initialize();ok=ok && world_net.host && world_net.desired==WORLD_DISABLE_AI && world_net.revision==1;
    ok=ok && world_network_command("/npcs on") && !world_net.desired && world_net.revision==2 &&
        !GetPrivateProfileIntW(L"server",L"disable_npcs",9,path);
    ok=ok && world_network_command("/npcs off") && world_net.desired==WORLD_DISABLE_AI && world_net.revision==3;
    ok=ok && world_network_command("/npcs off") && world_net.revision==3;
    NetAux packet={.kind=AUX_WORLD_RULES_ACK,.peer=2,.stream=200,.bytes=sizeof(WorldRulesAck)};
    WorldRulesAck ack={3,101,WORLD_DISABLE_AI,WORLD_APPLIED};memcpy(packet.data,&ack,sizeof(ack));
    world_network_receive(&packet);ok=ok && world_net.peer_status==WORLD_PENDING;
    ack.host_stream=100;memcpy(packet.data,&ack,sizeof(ack));world_network_receive(&packet);
    ok=ok && world_net.peer_status==WORLD_APPLIED;
    SetEnvironmentVariableW(L"FH6MP_IS_HOST",L"0");net.peer=2;net.stream=201;net.remote_peer=1;net.remote_stream=100;
    memset(&world_net,0,sizeof(world_net));world_network_initialize();
    ok=ok && !world_net.host && world_network_command("/npcs on") && GetPrivateProfileIntW(L"server",L"disable_npcs",0,path)==1;
    packet=(NetAux){.kind=AUX_WORLD_RULES,.peer=1,.stream=100,.bytes=sizeof(WorldRules)};
    WorldRules rules={WORLD_RULES_VERSION,WORLD_DISABLE_AI,3,200};memcpy(packet.data,&rules,sizeof(rules));
    world_network_receive(&packet);ok=ok && !world_net.policy.received;
    rules.recipient_stream=201;memcpy(packet.data,&rules,sizeof(rules));world_network_receive(&packet);
    ok=ok && world_net.policy.received && world_net.policy.status==WORLD_PENDING && world_net.desired==WORLD_DISABLE_AI;
    rules.revision=2;rules.flags=0;memcpy(packet.data,&rules,sizeof(rules));world_network_receive(&packet);
    ok=ok && world_net.policy.revision==3 && world_net.desired==WORLD_DISABLE_AI;
    world_network_tick(NULL,NULL);ok=ok && world_net.policy.status==WORLD_UNSUPPORTED && world_net.local_actual==0;
    net.active=FALSE;world_network_tick(NULL,NULL);
    ok=ok && !world_net.policy.received && !world_net.desired && world_net.local_status==WORLD_APPLIED;
    net=saved_net;world_net=saved_world;session_net=saved_session;sp_module_route=saved_route;
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",old_config[0] ? old_config:NULL);SetEnvironmentVariableW(L"FH6MP_IS_HOST",old_host[0] ? old_host:NULL);
    DeleteFileW(path);
    puts(ok ? "WORLD_NETWORK_FIXTURE host_permissions=persisted revision_and_stream_bound=yes unsupported_not_applied=yes disconnect_restore=yes PASS":"WORLD_NETWORK_FIXTURE=FAIL");
    return ok;
}
