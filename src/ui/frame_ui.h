/* Versioned helper -> in-process renderer ABI. All access uses the named mutex. */
#pragma once
#include <stdint.h>
enum { FRAME_UI_MAGIC=0x31495546, FRAME_UI_WIDTH=1024, FRAME_UI_HEIGHT=1024,
       FRAME_UI_TAG_Y=480, FRAME_UI_BYTES=1024*1024*4 };
typedef struct {
    uint32_t magic,bytes;
    uint64_t heartbeat,window;
    uint32_t visible,panel_width,panel_height,tag_visible;
    float tag_x,tag_y;
    uint32_t status,frames,error,reserved; /* renderer diagnostics */
    uint64_t tag_base,tag_owner,tag_source_at;
    uint32_t trainer_visible,trainer_reserved;
    unsigned char pixels[FRAME_UI_BYTES]; /* BGRA, straight alpha */
} FrameUI;
enum { FRAME_UI_WAITING=1,FRAME_UI_HOOKED,FRAME_UI_DRAWING,FRAME_UI_FAILED };
static BOOL frame_ui_lock(HANDLE mutex,DWORD timeout)
{
    DWORD result=WaitForSingleObject(mutex,timeout);
    return result==WAIT_OBJECT_0 || result==WAIT_ABANDONED;
}
static void frame_ui_names(DWORD pid,WCHAR mapping[80],WCHAR mutex[80])
{
    swprintf(mapping,80,L"Local\\FH6MP.FrameUI.4.%lu",pid);
    swprintf(mutex,80,L"Local\\FH6MP.FrameUI.Lock.4.%lu",pid);
}
