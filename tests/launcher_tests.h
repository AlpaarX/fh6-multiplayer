#pragma once
static SOCKET test_socket(const struct sockaddr_in *address)
{
    SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);DWORD timeout=150;
    setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(const char *)&timeout,sizeof(timeout));
    if(connect(s,(const struct sockaddr *)address,sizeof(*address))) { closesocket(s);return INVALID_SOCKET; }return s;
}
static int launcher_self_test(void)
{
    char report_path[2048]="launcher-self-test.log";
    GetEnvironmentVariableA("FH6MP_TEST_REPORT",report_path,sizeof(report_path));
    FILE *report=fopen(report_path,"w");if(!report)return 1;
    BOOL ok=TRUE;unsigned char key[16];
    parse_line("SPAWN_REFUSED=preflight-or-not-parked native_checks=1 speed_m_s=1.0");
    ok=failure_reason==FAIL_PARK && had_failure;
    failure_reason=FAIL_NONE;had_failure=FALSE;
    fprintf(report,"PARKED_PREFLIGHT_FRIENDLY_ERROR=%s\n",ok ? "PASS":"FAIL");
    parse_line("NETWORK_AUTH_REFUSED=admission-timeout-or-invalid-server-proof");
    parse_line("NETWORK_REFUSED=game-or-config");
    ok=ok && failure_reason==FAIL_AUTH && had_failure;
    failure_reason=FAIL_NONE;had_failure=FALSE;
    fprintf(report,"AUTHENTICATION_ERROR_PRESERVED_NO_DOWNGRADE=%s\n",ok ? "PASS":"FAIL");
    parse_line("NETWORK_AUTH_REFUSED=server-capabilities-incompatible update_matching_pair=yes");
    parse_line("NETWORK_REFUSED=game-or-config");
    ok=ok && failure_reason==FAIL_CAPABILITIES && had_failure;
    failure_reason=FAIL_NONE;had_failure=FALSE;
    parse_line("NETWORK_AUTH_REFUSED=capability-timeout-or-invalid-response update_matching_pair=yes");
    parse_line("NETWORK_REFUSED=game-or-config");
    ok=ok && failure_reason==FAIL_CAPABILITIES && had_failure;
    failure_reason=FAIL_NONE;had_failure=FALSE;
    fprintf(report,"CAPABILITY_ERROR_PRESERVED=%s\n",ok ? "PASS":"FAIL");
    ok=ok && pose_room_parse("0123456789abcdef0123456789ABCDEF",key) && !pose_room_parse("not-a-key",key);
    NetPose a={.kind=1,.peer=1,.stream=101,.sequence=1,.car_id=4222,.position={10,20,30},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    memcpy(a.magic,"FH6POSE1",8);memcpy(a.room,key,16);
    ok=ok && pose_wire_valid(&a,key);NetPose invalid=a;invalid.basis[0]=-1;
    ok=ok && !pose_wire_valid(&invalid,key);invalid=a;invalid.position[0]=NAN;
    ok=ok && !pose_wire_valid(&invalid,key);
    fprintf(report,"WIRE_VALIDATION=%s\n",ok ? "PASS":"FAIL");
    LauncherRelay r={.socket=INVALID_SOCKET};ok=ok && relay_open(&r,0,key);
    struct sockaddr_in address;int length=sizeof(address);
    if(ok)ok=getsockname(r.socket,(struct sockaddr *)&address,&length)==0;
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    struct sockaddr_in remote=address;remote.sin_addr.s_addr=htonl(0xc0a80114);
    ok=ok && relay_role_allowed(1,&address) && relay_role_allowed(2,&remote) &&
        !relay_role_allowed(1,&remote) && !relay_role_allowed(3,&address);
    fprintf(report,"HOST_ROLE_LOOPBACK_ONLY_REMOTE_HOST_CLAIM_REFUSED=%s\n",ok ? "PASS":"FAIL");
    SOCKET first=test_socket(&address),second=test_socket(&address),third=test_socket(&address);
    ok=ok && first!=INVALID_SOCKET && second!=INVALID_SOCKET && third!=INVALID_SOCKET;
    NetPose b=a,received;b.peer=2;b.stream=202;
    if(ok) {
        send(first,(const char *)&a,sizeof(a),0);Sleep(10);relay_step(&r);
        send(second,(const char *)&b,sizeof(b),0);Sleep(10);relay_step(&r);
        ok=recv(first,(char *)&received,sizeof(received),0)==sizeof(received) && received.peer==2 &&
            recv(second,(char *)&received,sizeof(received),0)==sizeof(received) && received.peer==1;
    }
    fprintf(report,"REAL_UDP_JOIN_CACHE_TWO_WAY=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        ++b.sequence;send(second,(const char *)&b,sizeof(b),0);Sleep(10);relay_step(&r);
        ok=recv(first,(char *)&received,sizeof(received),0)==sizeof(received) && received.sequence==2 &&
            recv(second,(char *)&received,sizeof(received),0)==SOCKET_ERROR;
        send(second,(const char *)&b,sizeof(b),0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&received,sizeof(received),0)==SOCKET_ERROR;
        invalid=b;invalid.stream=909;++invalid.sequence;send(second,(const char *)&invalid,sizeof(invalid),0);
        invalid=b;invalid.peer=3;send(third,(const char *)&invalid,sizeof(invalid),0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&received,sizeof(received),0)==SOCKET_ERROR && recv(third,(char *)&received,sizeof(received),0)==SOCKET_ERROR;
    }
    fprintf(report,"NO_SELF_ECHO_REPLAY_TAKEOVER_OR_THIRD_PEER=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetAux message={.kind=AUX_CHAT,.peer=1,.stream=101,.sequence=1,.bytes=5},reply;
        memcpy(message.magic,"FH6AUX01",8);memcpy(message.room,key,16);memcpy(message.data,"hello",5);
        ULONGLONG seen=0;int owner=-1;
        for(int i=0;i<2;i++)if(r.peers[i].used && r.peers[i].pose.peer==1) { owner=i;seen=r.peers[i].seen; }
        send(first,(const char *)&message,57,0);Sleep(10);relay_step(&r);
        ok=owner>=0 && recv(second,(char *)&reply,sizeof(reply),0)==57 && reply.kind==AUX_CHAT &&
            !memcmp(reply.data,"hello",5) && r.peers[owner].seen==seen &&
            recv(first,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        /* Auxiliary traffic must belong to the registered address and stream. */
        send(third,(const char *)&message,57,0);message.stream=999;
        send(first,(const char *)&message,57,0);Sleep(10);relay_step(&r);
        ok=ok && recv(second,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        message.stream=101;message.kind=AUX_SPEC_CHUNK;message.bytes=17;
        memset(message.data,0,17);message.data[16]=42;
        send(first,(const char *)&message,69,0);Sleep(10);relay_step(&r);
        ok=ok && recv(second,(char *)&reply,sizeof(reply),0)==69 && reply.kind==AUX_SPEC_CHUNK && reply.data[16]==42;
    }
    fprintf(report,"AUX_CHAT_CUSTOMIZATION_REGISTERED_PEER_NO_KEEPALIVE=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetAux ping={.kind=AUX_PING,.peer=1,.stream=101,.sequence=10,.bytes=8},reply;
        memcpy(ping.magic,"FH6AUX01",8);memcpy(ping.room,key,16);uint64_t stamp=12345;memcpy(ping.data,&stamp,8);
        send(first,(const char *)&ping,60,0);Sleep(10);relay_step(&r);
        ok=recv(first,(char *)&reply,sizeof(reply),0)==60 && reply.kind==AUX_PONG && !memcmp(reply.data,&stamp,8) &&
            recv(second,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        send(third,(const char *)&ping,60,0);Sleep(10);relay_step(&r);
        ok=ok && recv(third,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        NetAux identity={.kind=AUX_IDENTITY,.peer=1,.stream=101,.sequence=11,.bytes=12};
        memcpy(identity.magic,"FH6AUX01",8);memcpy(identity.room,key,16);memcpy(identity.data,"Linux Driver",12);
        send(first,(const char *)&identity,64,0);Sleep(10);relay_step(&r);
        ok=ok && recv(second,(char *)&reply,sizeof(reply),0)==64 && reply.kind==AUX_IDENTITY && !memcmp(reply.data,"Linux Driver",12);
    }
    fprintf(report,"PLAYER_NAME_AND_AUTHENTICATED_SERVER_PING=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetPoseTimed first_timed={.pose=a,.sampled_us=9000000000ULL},second_timed={.pose=b,.sampled_us=8000000000ULL},received_timed;
        ++first_timed.pose.sequence;
        send(first,(const char *)&first_timed,sizeof(first_timed),0);Sleep(10);relay_step(&r);
        /* The older second peer still receives the original 112-byte format. */
        ok=recv(second,(char *)&received_timed,sizeof(received_timed),0)==sizeof(NetPose);
        ++second_timed.pose.sequence;
        send(second,(const char *)&second_timed,sizeof(second_timed),0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&received_timed,sizeof(received_timed),0)==sizeof(NetPoseTimed) && received_timed.sampled_us==8000000000ULL;
        NetPosePacket decoded;
        ok=ok && pose_packet_read(&second_timed,sizeof(second_timed),key,&decoded);
        second_timed.sampled_us=0;
        ok=ok && !pose_packet_read(&second_timed,sizeof(second_timed),key,&decoded) &&
            !pose_packet_read(&second_timed,sizeof(second_timed)-1,key,&decoded);
        a=first_timed.pose;b=second_timed.pose;++a.sequence;
        send(first,(const char *)&a,sizeof(a),0);Sleep(10);relay_step(&r);
        ok=ok && recv(second,(char *)&received_timed,sizeof(received_timed),0)==sizeof(NetPose);
    }
    fprintf(report,"TIMED_POSE_FORWARD_LEGACY_DOWNGRADE_AND_INVALID_EXTENSION=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetPoseEngine engine_a={.pose=a,.sampled_us=9000000001ULL,.engine={.magic={'E','N','G','1'},.rpm=2300,.running=1}};
        NetPoseEngine engine_b={.pose=b,.sampled_us=8000000001ULL,.engine={.magic={'E','N','G','1'},.rpm=4500,.running=1}};NetPosePacket received_engine,decoded;
        ++engine_a.pose.sequence;++engine_b.pose.sequence;
        send(first,(const char *)&engine_a,sizeof(engine_a),0);Sleep(10);relay_step(&r);
        ok=recv(second,(char *)&received_engine,sizeof(received_engine),0)==sizeof(NetPoseTimed);
        send(second,(const char *)&engine_b,sizeof(engine_b),0);Sleep(10);relay_step(&r);
        int bytes=recv(first,(char *)&received_engine,sizeof(received_engine),0);
        ok=ok && bytes==sizeof(NetPoseEngine) && pose_packet_read(&received_engine,bytes,key,&decoded) &&
            decoded.engine.rpm==4500 && decoded.engine.running==1;
        NetPoseEngine invalid_engine=engine_b;invalid_engine.engine.rpm=NAN;
        ok=ok && !pose_packet_read(&invalid_engine,sizeof(invalid_engine),key,&decoded);
        invalid_engine.engine.rpm=30001;ok=ok && !pose_packet_read(&invalid_engine,sizeof(invalid_engine),key,&decoded);
        invalid_engine.engine.rpm=1000;invalid_engine.engine.running=2;
        ok=ok && !pose_packet_read(&invalid_engine,sizeof(invalid_engine),key,&decoded);
        engine_b.engine.rpm=0;engine_b.engine.running=0;++engine_b.pose.sequence;
        send(second,(const char *)&engine_b,sizeof(engine_b),0);Sleep(10);relay_step(&r);
        bytes=recv(first,(char *)&received_engine,sizeof(received_engine),0);
        ok=ok && bytes==sizeof(NetPoseEngine) && pose_packet_read(&received_engine,bytes,key,&decoded) && !decoded.engine.running;
        a=engine_a.pose;b=engine_b.pose;
    }
    fprintf(report,"ENGINE_RPM_UDP_CAPABILITY_LEGACY_DOWNGRADE_ENGINE_OFF_AND_VALIDATION=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetPosePacket wheels_a={.pose=a,.sampled_us=9000000002ULL,.engine={.magic={'E','N','G','1'},.rpm=2500,.running=1},.wheels={.magic={'W','H','E','1'},.steering=.25f,.phase={1,2,-1,-2},.speed={10,20,30,40}}};
        NetPosePacket wheels_b=wheels_a,received_wheels,decoded;wheels_b.pose=b;
        ++wheels_a.pose.sequence;++wheels_b.pose.sequence;
        send(first,(const char *)&wheels_a,sizeof(wheels_a),0);Sleep(10);relay_step(&r);
        ok=recv(second,(char *)&received_wheels,sizeof(received_wheels),0)==sizeof(NetPoseEngine);
        send(second,(const char *)&wheels_b,sizeof(wheels_b),0);Sleep(10);relay_step(&r);
        int bytes=recv(first,(char *)&received_wheels,sizeof(received_wheels),0);
        ok=ok && bytes==sizeof(NetPosePacket) && pose_packet_read(&received_wheels,bytes,key,&decoded) && decoded.wheels.phase[1]==2 && decoded.wheels.speed[3]==40;
        wheels_b.wheels.phase[0]=NAN;ok=ok && !pose_packet_read(&wheels_b,sizeof(wheels_b),key,&decoded);
        a=wheels_a.pose;b=wheels_b.pose;
    }
    fprintf(report,"WHEELS_UDP_CAPABILITY_ENGINE_DOWNGRADE_AND_INVALID_REFUSAL=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        NetSpawn spawn={.recipient_stream=202,.position={10,20,30}};memcpy(spawn.basis,a.basis,48);
        NetAux offer={.kind=AUX_SPAWN,.peer=1,.stream=101,.sequence=100,.bytes=sizeof(spawn)},reply;
        memcpy(offer.magic,"FH6AUX01",8);memcpy(offer.room,key,16);memcpy(offer.data,&spawn,sizeof(spawn));
        send(first,(const char *)&offer,52+offer.bytes,0);Sleep(10);relay_step(&r);
        ok=recv(second,(char *)&reply,sizeof(reply),0)==52+sizeof(spawn) && reply.kind==AUX_SPAWN && !memcmp(reply.data,&spawn,sizeof(spawn));
        offer.peer=2;offer.stream=202;send(second,(const char *)&offer,52+offer.bytes,0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        offer.peer=1;offer.stream=101;send(third,(const char *)&offer,52+offer.bytes,0);Sleep(10);relay_step(&r);
        ok=ok && recv(second,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
        NetAux ack={.kind=AUX_SPAWN_ACK,.peer=2,.stream=202,.sequence=101,.bytes=sizeof(ChatAck)};ChatAck data={1,101,100};
        memcpy(ack.magic,"FH6AUX01",8);memcpy(ack.room,key,16);memcpy(ack.data,&data,sizeof(data));
        send(second,(const char *)&ack,52+ack.bytes,0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&reply,sizeof(reply),0)==52+sizeof(ChatAck) && reply.kind==AUX_SPAWN_ACK;
    }
    fprintf(report,"HOST_ONLY_JOIN_SPAWN_ACK_AND_GUEST_FORGERY_REFUSAL=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        WorldRules rules={WORLD_RULES_VERSION,WORLD_DISABLE_AI,1,202};
        NetAux request={.kind=AUX_WORLD_RULES,.peer=1,.stream=101,.sequence=110,.bytes=sizeof(rules)},reply;
        memcpy(request.magic,"FH6AUX01",8);memcpy(request.room,key,16);memcpy(request.data,&rules,sizeof(rules));
        send(first,(const char *)&request,52+request.bytes,0);Sleep(10);relay_step(&r);
        ok=recv(second,(char *)&reply,sizeof(reply),0)==52+sizeof(rules) && reply.kind==AUX_WORLD_RULES;
        request.peer=2;request.stream=202;
        send(second,(const char *)&request,52+request.bytes,0);
        request.peer=1;request.stream=101;
        send(second,(const char *)&request,52+request.bytes,0);
        /* Unsupported time/weather/economy commands fail closed at the relay,
         * rather than being forwarded for a client-side permission decision. */
        for(unsigned kind=16;kind<=18;kind++) {
            request.kind=kind;request.peer=2;request.stream=202;
            send(second,(const char *)&request,52+request.bytes,0);
        }
        Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR &&
            recv(second,(char *)&reply,sizeof(reply),0)==SOCKET_ERROR;
    }
    fprintf(report,"SERVER_REJECTS_GUEST_WORLD_ADMIN_UNKNOWN_COMMANDS_AND_HOST_SPOOF=%s\n",ok ? "PASS":"FAIL");
    if(ok) {
        ++b.sequence;b.kind=2;send(second,(const char *)&b,sizeof(b),0);Sleep(10);relay_step(&r);
        ok=recv(first,(char *)&received,sizeof(received),0)==sizeof(received) && received.kind==2 && received.peer==2;
        b.kind=1;b.stream=303;b.sequence=1;send(second,(const char *)&b,sizeof(b),0);Sleep(10);relay_step(&r);
        ok=ok && recv(first,(char *)&received,sizeof(received),0)==sizeof(received) &&
            recv(second,(char *)&received,sizeof(received),0)==sizeof(received);
        for(int i=0;i<2;i++)if(r.peers[i].used && r.peers[i].pose.peer==2)r.peers[i].seen=GetTickCount64()-3001;
        relay_step(&r);ok=ok && recv(first,(char *)&received,sizeof(received),0)==sizeof(received) && received.kind==2 && received.sequence==2;
    }
    fprintf(report,"LEAVE_REJOIN_TIMEOUT_NEWER_SEQUENCE=%s\n",ok ? "PASS":"FAIL");
    closesocket(first);closesocket(second);closesocket(third);relay_close(&r);
    /* Separate-process handshake exercises the same named event used by the
     * real native helper; never injects or opens the game. */
    WCHAR name[128],exe[2048],command[2200];
    swprintf(name,128,L"Local\\FH6MPStop-Test-%lu",GetCurrentProcessId());
    HANDLE event=CreateEventW(NULL,TRUE,FALSE,name);SetEnvironmentVariableW(L"FH6MP_STOP_EVENT",name);
    GetModuleFileNameW(NULL,exe,2048);swprintf(command,2200,L"\"%ls\" --worker-fixture",exe);
    STARTUPINFOW startup={.cb=sizeof(startup)};PROCESS_INFORMATION child_process={0};
    BOOL created=CreateProcessW(exe,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&child_process);
    if(created) {
        Sleep(300);SetEvent(event);DWORD code=1;
        BOOL ended=WaitForSingleObject(child_process.hProcess,5000)==WAIT_OBJECT_0;
        if(ended)GetExitCodeProcess(child_process.hProcess,&code);
        ok=ok && ended && code==0;
        CloseHandle(child_process.hThread);CloseHandle(child_process.hProcess);
    }else ok=FALSE;
    CloseHandle(event);
    fprintf(report,"CHILD_GRACEFUL_DISCONNECT_EVENT=%s\n",ok ? "PASS":"FAIL");
    fprintf(report,"LAUNCHER_SELF_TEST=%s\n",ok ? "PASS":"FAIL");fclose(report);return ok ? 0:1;
}
