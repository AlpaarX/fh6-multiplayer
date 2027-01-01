/* Read-only camera/proxy sampling for the graphics-frame name label. */
#pragma once
#include "ui/player_tag_sample.h"
static int player_tag_read(void *process,uint64_t address,void *out,size_t bytes)
{ return read_exact((HANDLE)process,(ULONG_PTR)address,out,bytes); }
static void player_tag_tick(HANDLE process,ULONG_PTR base,ULONG_PTR owner)
{
    static ULONGLONG last;static unsigned previous=99;ULONGLONG now=GetTickCount64();
    if(now-last<30)return;last=now;
    BOOL valid=owner && !chat_ui.paused && net.active && foreground(chat_ui.game_pid);
    unsigned state=!owner ? 0:!valid ? 1:2;
    BOOL source=valid;
    float point[2]={0};
    if(valid) { state=3;valid=player_tag_sample(player_tag_read,process,base,owner,point);if(valid)state=4; }
    if(state!=previous) {
        static const char *reasons[]={"no-proxy","paused-unfocused-or-disconnected","camera-or-car-unavailable","offscreen-or-distant","projected"};
        printf("PLAYER_TAG visible=%s reason=%s x=%.4f y=%.4f read_only=yes\n",valid ? "yes":"no",reasons[state],point[0],point[1]);fflush(NULL);previous=state;
    }
    if(!chat_ui.initialized)return;
    EnterCriticalSection(&chat_ui.lock);chat_ui.tag_base=base;chat_ui.tag_owner=source ? owner:0;chat_ui.tag_valid=valid;chat_ui.tag_x=point[0];chat_ui.tag_y=point[1];chat_ui.tag_at=now;LeaveCriticalSection(&chat_ui.lock);
}
