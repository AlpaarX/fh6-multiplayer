#pragma once
/* Input/render state only. Native actions are drained by the helper thread. */
enum { TRAINER_WIDTH=740,TRAINER_HEIGHT=430,TRAINER_ATLAS_Y=512,TRAINER_ROWS=5 };
static struct {
    BOOL enabled,open,editing,f6_down,airbreak,npcs,host,busy;
    unsigned row,weather,minutes,money,pending,value;
    BOOL swallowed[256];
    WCHAR status[160];
} trainer_ui={.minutes=720,.money=1000000,.status=L"Select a feature. Enter applies the selected value."};
static const WCHAR *trainer_weather_names[]={L"Default",L"Clear",L"Cloudy",L"Overcast",L"Rain",L"Storm"};
/* Called with chat_ui.lock held. F6 is edge-triggered, including autorepeat. */
static BOOL trainer_input(DWORD vk,BOOL down)
{
    if(!trainer_ui.enabled || vk>255)return FALSE;
    if(!down) {
        if(vk==VK_F6)trainer_ui.f6_down=FALSE;
        BOOL consumed=trainer_ui.swallowed[vk];trainer_ui.swallowed[vk]=FALSE;return consumed;
    }
    if(vk==VK_F6) {
        if(!trainer_ui.f6_down) { trainer_ui.open=!trainer_ui.open;trainer_ui.editing=FALSE; }
        trainer_ui.f6_down=TRUE;trainer_ui.swallowed[vk]=TRUE;return TRUE;
    }
    if(!trainer_ui.open || vk==VK_F7)return FALSE;
    trainer_ui.swallowed[vk]=TRUE;
    if(vk==VK_ESCAPE) { if(trainer_ui.editing)trainer_ui.editing=FALSE;else trainer_ui.open=FALSE;return TRUE; }
    if(trainer_ui.busy)return TRUE;
    if(vk==VK_UP || vk==VK_DOWN) {
        trainer_ui.row=(trainer_ui.row+(vk==VK_UP ? TRAINER_ROWS-1:1))%TRAINER_ROWS;trainer_ui.editing=FALSE;
    } else if(vk==VK_LEFT || vk==VK_RIGHT) {
        int d=vk==VK_LEFT ? -1:1;
        if(trainer_ui.row==0) {
            int64_t next=(int64_t)trainer_ui.money+d*100000;
            trainer_ui.money=(unsigned)(next<0 ? 0:next>999999999 ? 999999999:next);
        }
        if(trainer_ui.row==1)trainer_ui.minutes=(trainer_ui.minutes+1440+d*15)%1440;
        if(trainer_ui.row==2)trainer_ui.weather=(trainer_ui.weather+6+d)%6;
    } else if(trainer_ui.row==0 && ((vk>='0' && vk<='9') || (vk>=VK_NUMPAD0 && vk<=VK_NUMPAD9))) {
        unsigned digit=vk>=VK_NUMPAD0 ? vk-VK_NUMPAD0:vk-'0';
        if(!trainer_ui.editing) { trainer_ui.money=0;trainer_ui.editing=TRUE; }
        if(trainer_ui.money<=(999999999-digit)/10)trainer_ui.money=trainer_ui.money*10+digit;
    } else if(trainer_ui.row==0 && vk==VK_BACK) { trainer_ui.money/=10;trainer_ui.editing=TRUE; }
    else if(vk==VK_DELETE && trainer_ui.row==1) { trainer_ui.pending=6;trainer_ui.busy=TRUE; }
    else if(vk==VK_RETURN) {
        trainer_ui.pending=trainer_ui.row+1;trainer_ui.value=trainer_ui.row==0 ? trainer_ui.money:trainer_ui.row==1 ? trainer_ui.minutes:trainer_ui.weather;
        trainer_ui.busy=TRUE;trainer_ui.editing=FALSE;lstrcpyW(trainer_ui.status,L"Applying; waiting for native confirmation...");
    }
    return TRUE;
}
static void trainer_fill(HDC dc,int x,int y,int width,int height,COLORREF color)
{
    HBRUSH brush=CreateSolidBrush(color);RECT r={x,y,x+width,y+height};FillRect(dc,&r,brush);DeleteObject(brush);
}
static void trainer_text(HDC dc,const WCHAR *text,int x,int y,int w,int h,UINT align,COLORREF color)
{
    RECT r={x,y+TRAINER_ATLAS_Y,x+w,y+TRAINER_ATLAS_Y+h};SetTextColor(dc,color);
    DrawTextW(dc,text,-1,&r,align|DT_NOPREFIX);
}
static void trainer_paint(HDC dc)
{
    /* Standalone startup never calls chat_paint. Own the font/background state
     * rather than inheriting opaque white text rectangles from a fresh DC. */
    int saved=SaveDC(dc);if(!saved)return;
    SetBkMode(dc,TRANSPARENT);SetTextAlign(dc,TA_LEFT|TA_TOP);
    HFONT body=CreateFontW(-17,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    SelectObject(dc,body ? body:GetStockObject(DEFAULT_GUI_FONT));
    const COLORREF green=RGB(0,202,0),white=RGB(250,250,250),muted=RGB(185,190,199);
    const UINT left=DT_LEFT|DT_SINGLELINE|DT_VCENTER,right=DT_RIGHT|DT_SINGLELINE|DT_VCENTER;
    trainer_fill(dc,0,TRAINER_ATLAS_Y,440,TRAINER_HEIGHT,RGB(32,35,41));
    trainer_fill(dc,0,TRAINER_ATLAS_Y,440,100,green);
    HFONT title=CreateFontW(-44,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Arial Black");
    HGDIOBJ old=SelectObject(dc,title);trainer_text(dc,L"TRAINER",0,0,440,100,DT_CENTER|DT_SINGLELINE|DT_VCENTER,white);
    SelectObject(dc,old);DeleteObject(title);
    trainer_fill(dc,0,TRAINER_ATLAS_Y+100,440,34,RGB(6,8,12));
    WCHAR count[20];swprintf(count,20,L"%u / 5",trainer_ui.row+1);
    trainer_text(dc,L"FORZA HORIZON 6",12,100,330,34,left,white);trainer_text(dc,count,360,100,68,34,right,white);
    const WCHAR *labels[]={L"Set money",L"Time of day",L"Weather",L"Airbreak",L"NPCs"};
    for(unsigned i=0;i<5;i++) {
        int y=134+i*40;BOOL selected=trainer_ui.row==i;
        if(selected)trainer_fill(dc,0,TRAINER_ATLAS_Y+y,440,40,green);
        WCHAR value[64];
        if(i==0)swprintf(value,64,L"%u CR%ls",trainer_ui.money,trainer_ui.editing ? L"_":L"");
        else if(i==1)swprintf(value,64,L"< %02u:%02u >",trainer_ui.minutes/60,trainer_ui.minutes%60);
        else if(i==2)swprintf(value,64,L"< %ls >",trainer_weather_names[trainer_ui.weather]);
        else if(i==3)lstrcpyW(value,trainer_ui.airbreak ? L"[ ON ]":L"[ OFF ]");
        else lstrcpyW(value,trainer_ui.npcs ? L"[ ON ]":L"[ OFF ]");
        trainer_text(dc,labels[i],12,y,220,40,left,white);trainer_text(dc,value,225,y,203,40,right,white);
    }
    trainer_fill(dc,12,TRAINER_ATLAS_Y+348,416,1,RGB(105,109,117));
    trainer_text(dc,L"Arrows  Navigate / change",12,356,416,26,left,muted);
    trainer_text(dc,L"Enter  Apply     Esc  Back     F6  Close",12,384,416,30,left,white);
    trainer_fill(dc,452,TRAINER_ATLAS_Y,288,276,RGB(40,38,41));trainer_fill(dc,452,TRAINER_ATLAS_Y,288,4,green);
    trainer_text(dc,L"FEATURE INFO",464,12,264,32,left,white);
    const WCHAR *help[]={
        L"Type an amount. Enter sets your profile credits. The game saves the change through its normal profile sync.",
        L"Left / Right changes time by 15 minutes. Enter holds that time. Delete restores normal progression.",
        L"Left / Right selects weather. Enter applies it. Default restores the original weather controls.",
        L"Park first. Enter toggles flight. Close menu to move: W/S, A/D, Q/E turn, Shift up, Ctrl down.",
        L"Enter toggles local traffic and Drivatars. Changes are temporary and restored when the trainer stops."
    };
    trainer_text(dc,help[trainer_ui.row],464,56,264,104,DT_LEFT|DT_WORDBREAK,muted);
    trainer_text(dc,trainer_ui.status,464,168,264,100,DT_LEFT|DT_WORDBREAK,white);
    RestoreDC(dc,saved);if(body)DeleteObject(body);
}
