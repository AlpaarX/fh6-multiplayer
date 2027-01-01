/* DX12 graphics-frame text compositor. No engine offsets or game-code patches.
 * Queue discovery follows actual PRESENT barriers through ExecuteCommandLists;
 * a random direct queue is never used. Three independent frame slots are reused
 * only after GPU completion. Present never waits; resize/retirement drain slots
 * before releasing their backbuffer references.
 * DLL + trampolines remain resident until process exit. A stale/disconnected
 * producer draws nothing. Never unload code that a render thread can enter.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define WIDL_C_INLINE_WRAPPERS
#define INITGUID
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "ui/frame_ui.h"
#include "ui/player_tag_sample.h"
#include "vendor/minhook/include/MinHook.h"

static HRESULT (STDMETHODCALLTYPE *real_present)(IDXGISwapChain*,UINT,UINT);
static HRESULT (STDMETHODCALLTYPE *real_present1)(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
static HRESULT (STDMETHODCALLTYPE *real_resize)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
static HRESULT (STDMETHODCALLTYPE *real_resize1)(IDXGISwapChain3*,UINT,UINT,UINT,DXGI_FORMAT,UINT,const UINT*,IUnknown*const*);
static void (STDMETHODCALLTYPE *real_barrier)(ID3D12GraphicsCommandList*,UINT,const D3D12_RESOURCE_BARRIER*);
static void (STDMETHODCALLTYPE *real_execute)(ID3D12CommandQueue*,UINT,ID3D12CommandList*const*);
static HRESULT (STDMETHODCALLTYPE *real_reset)(ID3D12GraphicsCommandList*,ID3D12CommandAllocator*,ID3D12PipelineState*);
static void (STDMETHODCALLTYPE *real_enhanced)(ID3D12GraphicsCommandList7*,UINT32,const D3D12_BARRIER_GROUP*);
static SRWLOCK tracking_lock=SRWLOCK_INIT,draw_lock=SRWLOCK_INIT;
/* Weak resource/list identities: never dereferenced or retained across resize. */
static struct { ID3D12GraphicsCommandList *list; ID3D12Resource *resource; } recorded[512];
static struct { ID3D12Resource *resource; ID3D12CommandQueue *queue; } submitted[64];
static unsigned record_cursor,submit_cursor;
static FrameUI *shared,*snapshot;
static HANDLE mapping,mutex;
static ID3D12Device *device;
static ID3D12CommandAllocator *allocator;
static ID3D12GraphicsCommandList *commands;
static ID3D12Fence *fence;
static ID3D12RootSignature *root;
static ID3D12PipelineState *pipeline;
static ID3D12DescriptorHeap *rtv_heap,*srv_heap;
static ID3D12Resource *texture,*upload;
static unsigned char *upload_pixels;
static DXGI_FORMAT pipeline_format;
typedef struct {
    ID3D12CommandAllocator *allocator;ID3D12GraphicsCommandList *commands;
    ID3D12Fence *fence;ID3D12DescriptorHeap *rtv_heap,*srv_heap;
    ID3D12Resource *texture,*upload,*buffer;ID3D12CommandQueue *queue;
    unsigned char *pixels;UINT64 value;BOOL ready,pending,unfenced;
} FrameSlot;
static FrameSlot slots[3],*current_slot;
static unsigned slot_cursor;
static volatile LONG resizing;
static BOOL poisoned;
static BOOL have_snapshot;
static volatile LONG disabled;
static SRWLOCK lifecycle_lock=SRWLOCK_INIT;
static LONG install_state;
/* NVIDIA's documented third-party native-interface query; no SDK offsets. */
static const GUID native_interface={0xadec44e2,0x61f0,0x45c3,{0xad,0x9f,0x1b,0x37,0x37,0x92,0x84,0xff}};
static void trace(LONG bits)
{ if(shared)InterlockedOr((volatile LONG*)&shared->reserved,bits); }
#define RELEASE(p) do { if(p) { IUnknown_Release((IUnknown*)(p)); (p)=NULL; } } while(0)
#define CHECK(call) do { HRESULT result_=(call); if(FAILED(result_)) { shared_status(FRAME_UI_FAILED,result_); return FALSE; } } while(0)
static void shared_status(UINT status,HRESULT error)
{
    if(mutex && frame_ui_lock(mutex,0)) {
        shared->status=status;shared->error=(uint32_t)error;ReleaseMutex(mutex);
    }
}
static void STDMETHODCALLTYPE hook_barrier(ID3D12GraphicsCommandList *list,UINT count,const D3D12_RESOURCE_BARRIER *barriers)
{
    trace(128);
    AcquireSRWLockExclusive(&tracking_lock);
    for(UINT i=0;i<count;i++)if(barriers[i].Type==D3D12_RESOURCE_BARRIER_TYPE_TRANSITION &&
        barriers[i].Flags!=D3D12_RESOURCE_BARRIER_FLAG_BEGIN_ONLY &&
        barriers[i].Transition.StateAfter==D3D12_RESOURCE_STATE_PRESENT) {
        unsigned at=record_cursor++%512;recorded[at].list=list;recorded[at].resource=barriers[i].Transition.pResource;
    }
    ReleaseSRWLockExclusive(&tracking_lock);real_barrier(list,count,barriers);
}
static void STDMETHODCALLTYPE hook_enhanced(ID3D12GraphicsCommandList7 *list,UINT32 count,const D3D12_BARRIER_GROUP *groups)
{
    trace(256);AcquireSRWLockExclusive(&tracking_lock);
    for(UINT32 i=0;i<count;i++)if(groups[i].Type==D3D12_BARRIER_TYPE_TEXTURE)
        for(UINT32 j=0;j<groups[i].NumBarriers;j++)if(groups[i].pTextureBarriers[j].LayoutAfter==D3D12_BARRIER_LAYOUT_PRESENT) {
            unsigned at=record_cursor++%512;recorded[at].list=(ID3D12GraphicsCommandList*)list;recorded[at].resource=groups[i].pTextureBarriers[j].pResource;
        }
    ReleaseSRWLockExclusive(&tracking_lock);real_enhanced(list,count,groups);
}
static HRESULT STDMETHODCALLTYPE hook_reset(ID3D12GraphicsCommandList *list,ID3D12CommandAllocator *a,ID3D12PipelineState *p)
{
    HRESULT hr=real_reset(list,a,p);
    if(SUCCEEDED(hr)) {
        AcquireSRWLockExclusive(&tracking_lock);
        for(unsigned i=0;i<512;i++)if(recorded[i].list==list)recorded[i].list=NULL;
        ReleaseSRWLockExclusive(&tracking_lock);
    }
    return hr;
}
static void STDMETHODCALLTYPE hook_execute(ID3D12CommandQueue *queue,UINT count,ID3D12CommandList *const *lists)
{
    /* Publish after submission, retaining queues only (not backbuffers). */
    real_execute(queue,count,lists);
    trace(64);
    D3D12_COMMAND_QUEUE_DESC desc=ID3D12CommandQueue_GetDesc(queue);
    if(desc.Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)return;
    AcquireSRWLockExclusive(&tracking_lock);
    for(UINT j=0;j<count;j++)for(unsigned i=0;i<512;i++)if(recorded[i].list==(ID3D12GraphicsCommandList*)lists[j]) {
        unsigned at=64;
        for(unsigned k=0;k<64;k++)if(submitted[k].resource==recorded[i].resource) { at=k;break; }
        if(at==64)at=submit_cursor++%64;
        if(submitted[at].queue!=queue) { RELEASE(submitted[at].queue);ID3D12CommandQueue_AddRef(queue);submitted[at].queue=queue; }
        submitted[at].resource=recorded[i].resource;
    }
    ReleaseSRWLockExclusive(&tracking_lock);
}
static BOOL connect_shared(void)
{
    if(shared && mutex && snapshot)return TRUE;
    if(shared) { UnmapViewOfFile(shared);shared=NULL; }
    if(mapping) { CloseHandle(mapping);mapping=NULL; }
    if(mutex) { CloseHandle(mutex);mutex=NULL; }
    WCHAR name[80],lock_name[80];frame_ui_names(GetCurrentProcessId(),name,lock_name);
    mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);if(!mapping)return FALSE;
    shared=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(FrameUI));
    mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock_name);
    if(!shared || !mutex)return FALSE;
    snapshot=VirtualAlloc(NULL,sizeof(FrameUI),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    return snapshot!=NULL;
}
/* Called with draw_lock held. Keep resources referenced until the GPU is done,
 * but never wait in a Present callback for a slot to become available. */
static BOOL collect_slot(FrameSlot *s)
{
    if(!s->pending)return TRUE;
    if(s->unfenced)return FALSE;
    UINT64 completed=ID3D12Fence_GetCompletedValue(s->fence);
    if(completed==UINT64_MAX) { poisoned=TRUE;shared_status(FRAME_UI_FAILED,DXGI_ERROR_DEVICE_REMOVED); }
    else if(completed<s->value)return FALSE;
    RELEASE(s->buffer);RELEASE(s->queue);s->pending=FALSE;return TRUE;
}
static BOOL drain_frames(void)
{
    ULONGLONG start=GetTickCount64();
    for(;;) {
        BOOL ready=TRUE;for(unsigned i=0;i<3;i++)if(!collect_slot(&slots[i]))ready=FALSE;
        if(ready)return TRUE;
        if(GetTickCount64()-start>=2000)return FALSE;
        Sleep(1);
    }
}
static BOOL create_pipeline(DXGI_FORMAT format)
{
    if(pipeline && pipeline_format==format)return TRUE;
    for(unsigned i=0;i<3;i++)if(!collect_slot(&slots[i]))return FALSE;
    RELEASE(pipeline);
    const char *shader=
        "cbuffer C:register(b0){float4 dst;float4 uvrect;}"
        "struct V{float4 pos:SV_Position;float2 uv:TEXCOORD;};"
        "V vs(uint i:SV_VertexID){float2 p=float2((i<<1)&2,i&2);V o;"
        "o.pos=float4(dst.xy+p*dst.zw,0,1);o.uv=uvrect.xy+p*uvrect.zw;return o;}"
        "Texture2D tex:register(t0);SamplerState samp:register(s0);"
        "float4 ps(V i):SV_Target{return tex.Sample(samp,i.uv);}";
    ID3DBlob *vs=NULL,*ps=NULL,*errors=NULL;
    HRESULT hr=D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"vs","vs_5_0",0,0,&vs,&errors);RELEASE(errors);
    if(FAILED(hr)) { shared_status(FRAME_UI_FAILED,hr);return FALSE; }
    hr=D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"ps","ps_5_0",0,0,&ps,&errors);RELEASE(errors);
    if(FAILED(hr)) { RELEASE(vs);shared_status(FRAME_UI_FAILED,hr);return FALSE; }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc={0};
    desc.pRootSignature=root;desc.VS=(D3D12_SHADER_BYTECODE){ID3D10Blob_GetBufferPointer(vs),ID3D10Blob_GetBufferSize(vs)};
    desc.PS=(D3D12_SHADER_BYTECODE){ID3D10Blob_GetBufferPointer(ps),ID3D10Blob_GetBufferSize(ps)};
    desc.BlendState.RenderTarget[0]=(D3D12_RENDER_TARGET_BLEND_DESC){TRUE,FALSE,D3D12_BLEND_SRC_ALPHA,D3D12_BLEND_INV_SRC_ALPHA,D3D12_BLEND_OP_ADD,D3D12_BLEND_ONE,D3D12_BLEND_INV_SRC_ALPHA,D3D12_BLEND_OP_ADD,D3D12_LOGIC_OP_NOOP,D3D12_COLOR_WRITE_ENABLE_ALL};
    desc.SampleMask=~0u;desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;desc.RasterizerState.DepthClipEnable=TRUE;
    desc.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;desc.NumRenderTargets=1;desc.RTVFormats[0]=format;desc.SampleDesc.Count=1;
    hr=ID3D12Device_CreateGraphicsPipelineState(device,&desc,&IID_ID3D12PipelineState,(void**)&pipeline);
    RELEASE(vs);RELEASE(ps);if(FAILED(hr)) { shared_status(FRAME_UI_FAILED,hr);return FALSE; }
    pipeline_format=format;return TRUE;
}
static BOOL initialize(ID3D12Device *actual)
{
    if(device && device!=actual)return FALSE;
    if(!device) { device=actual;ID3D12Device_AddRef(device);
    D3D12_DESCRIPTOR_RANGE range={D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0};
    D3D12_ROOT_PARAMETER params[2]={0};params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[0].Constants.Num32BitValues=8;
    params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;params[1].DescriptorTable.NumDescriptorRanges=1;params[1].DescriptorTable.pDescriptorRanges=&range;
    D3D12_STATIC_SAMPLER_DESC sampler={.Filter=D3D12_FILTER_MIN_MAG_MIP_POINT,.AddressU=D3D12_TEXTURE_ADDRESS_MODE_CLAMP,.AddressV=D3D12_TEXTURE_ADDRESS_MODE_CLAMP,.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP,.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS,.MaxLOD=D3D12_FLOAT32_MAX,.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL};
    D3D12_ROOT_SIGNATURE_DESC rd={2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ID3DBlob *blob=NULL,*errors=NULL;HRESULT hr=D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&errors);RELEASE(errors);
    if(FAILED(hr))return FALSE;
    hr=ID3D12Device_CreateRootSignature(device,0,ID3D10Blob_GetBufferPointer(blob),ID3D10Blob_GetBufferSize(blob),&IID_ID3D12RootSignature,(void**)&root);RELEASE(blob);CHECK(hr);
    }
    if(!root)return FALSE;
    FrameSlot *s=NULL;
    for(unsigned i=0;i<3;i++) {
        unsigned at=(slot_cursor+i)%3;
        if(collect_slot(&slots[at])) { s=&slots[at];slot_cursor=(at+1)%3;break; }
    }
    if(!s || poisoned)return FALSE;
    if(!s->ready) {
    if(s->allocator)return FALSE; /* A partial initialization remains retired. */
    CHECK(ID3D12Device_CreateCommandAllocator(device,D3D12_COMMAND_LIST_TYPE_DIRECT,&IID_ID3D12CommandAllocator,(void**)&s->allocator));
    CHECK(ID3D12Device_CreateCommandList(device,0,D3D12_COMMAND_LIST_TYPE_DIRECT,s->allocator,NULL,&IID_ID3D12GraphicsCommandList,(void**)&s->commands));
    CHECK(ID3D12GraphicsCommandList_Close(s->commands));
    CHECK(ID3D12Device_CreateFence(device,0,D3D12_FENCE_FLAG_NONE,&IID_ID3D12Fence,(void**)&s->fence));
    D3D12_DESCRIPTOR_HEAP_DESC heap={.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV,.NumDescriptors=1};
    CHECK(ID3D12Device_CreateDescriptorHeap(device,&heap,&IID_ID3D12DescriptorHeap,(void**)&s->rtv_heap));
    heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CHECK(ID3D12Device_CreateDescriptorHeap(device,&heap,&IID_ID3D12DescriptorHeap,(void**)&s->srv_heap));
    D3D12_HEAP_PROPERTIES props={.Type=D3D12_HEAP_TYPE_DEFAULT,.CreationNodeMask=1,.VisibleNodeMask=1};
    D3D12_RESOURCE_DESC td={.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D,.Width=FRAME_UI_WIDTH,.Height=FRAME_UI_HEIGHT,.DepthOrArraySize=1,.MipLevels=1,.Format=DXGI_FORMAT_B8G8R8A8_UNORM,.SampleDesc={1,0}};
    CHECK(ID3D12Device_CreateCommittedResource(device,&props,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,NULL,&IID_ID3D12Resource,(void**)&s->texture));
    ID3D12Device_CreateShaderResourceView(device,s->texture,NULL,ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(s->srv_heap));
    props.Type=D3D12_HEAP_TYPE_UPLOAD;td=(D3D12_RESOURCE_DESC){.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER,.Width=FRAME_UI_BYTES,.Height=1,.DepthOrArraySize=1,.MipLevels=1,.SampleDesc={1,0},.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
    CHECK(ID3D12Device_CreateCommittedResource(device,&props,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_GENERIC_READ,NULL,&IID_ID3D12Resource,(void**)&s->upload));
    D3D12_RANGE empty={0,0};CHECK(ID3D12Resource_Map(s->upload,0,&empty,(void**)&s->pixels));s->ready=TRUE;
    }
    current_slot=s;allocator=s->allocator;commands=s->commands;fence=s->fence;
    rtv_heap=s->rtv_heap;srv_heap=s->srv_heap;texture=s->texture;upload=s->upload;upload_pixels=s->pixels;return TRUE;
}
static D3D12_RESOURCE_BARRIER transition(ID3D12Resource *resource,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER b={.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION};
    b.Transition.pResource=resource;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;b.Transition.StateBefore=before;b.Transition.StateAfter=after;return b;
}
static void quad(float x,float y,float w,float h,float source_y,float screen_w,float screen_h)
{
    float constants[8]={2*x/screen_w-1,1-2*y/screen_h,2*w/screen_w,-2*h/screen_h,0,source_y/FRAME_UI_HEIGHT,w/FRAME_UI_WIDTH,h/FRAME_UI_HEIGHT};
    ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(commands,0,8,constants,0);
    /* Six vertices require a quad; the vertex shader generates a 2x triangle,
     * clipped to the exact destination rectangle by the scissor. */
    D3D12_RECT clip={(LONG)x,(LONG)y,(LONG)(x+w),(LONG)(y+h)};
    ID3D12GraphicsCommandList_RSSetScissorRects(commands,1,&clip);ID3D12GraphicsCommandList_DrawInstanced(commands,3,1,0,0);
}
static int frame_tag_read(void *unused,uint64_t address,void *out,size_t bytes)
{
    (void)unused;SIZE_T received=0;
    return ReadProcessMemory(GetCurrentProcess(),(const void*)(UINT_PTR)address,out,bytes,&received) && received==bytes;
}
static void composite(IDXGISwapChain *swap,UINT flags)
{
    if(flags&DXGI_PRESENT_TEST || poisoned || disabled || resizing || !connect_shared() || !TryAcquireSRWLockExclusive(&draw_lock))return;
    if(disabled || resizing)goto done;
    for(unsigned i=0;i<3;i++)collect_slot(&slots[i]);
    trace(1);
    /* The helper holds the mutex while publishing a complete atlas. Reuse the
     * last complete frame during contention instead of making text disappear. */
    if(frame_ui_lock(mutex,0)) { memcpy(snapshot,shared,sizeof(FrameUI));ReleaseMutex(mutex);have_snapshot=TRUE; }
    if(!have_snapshot)goto done;
    if(snapshot->magic!=FRAME_UI_MAGIC || snapshot->bytes!=sizeof(FrameUI) || !snapshot->visible || GetTickCount64()-snapshot->heartbeat>500)goto done;
    trace(2);
    DXGI_SWAP_CHAIN_DESC desc;if(FAILED(IDXGISwapChain_GetDesc(swap,&desc)) || (UINT_PTR)desc.OutputWindow!=snapshot->window)goto done;
    trace(4);
    IDXGISwapChain3 *swap3=NULL;ID3D12Resource *buffer=NULL;ID3D12Device *actual=NULL;ID3D12CommandQueue *queue=NULL;
    if(FAILED(IDXGISwapChain_QueryInterface(swap,&IID_IDXGISwapChain3,(void**)&swap3)))goto done;
    HRESULT hr=IDXGISwapChain3_GetBuffer(swap3,IDXGISwapChain3_GetCurrentBackBufferIndex(swap3),&IID_ID3D12Resource,(void**)&buffer);RELEASE(swap3);if(FAILED(hr))goto done;
    trace(8);
    AcquireSRWLockShared(&tracking_lock);
    for(unsigned i=0;i<64;i++)if(submitted[i].resource==buffer) { queue=submitted[i].queue;ID3D12CommandQueue_AddRef(queue);break; }
    ReleaseSRWLockShared(&tracking_lock);
    if(!queue)goto release;
    trace(16);
    hr=ID3D12Resource_GetDevice(buffer,&IID_ID3D12Device,(void**)&actual);if(FAILED(hr) || !initialize(actual))goto release;
    trace(32);
    D3D12_RESOURCE_DESC bd=ID3D12Resource_GetDesc(buffer);
    /* SDR only until HDR luminance/color space is explicitly supported. */
    if(bd.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && bd.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) { shared_status(FRAME_UI_FAILED,DXGI_ERROR_UNSUPPORTED);goto release; }
    if(!create_pipeline(bd.Format))goto release;
    if(FAILED(ID3D12CommandAllocator_Reset(allocator)) || FAILED(real_reset(commands,allocator,pipeline)))goto release;
    memcpy(upload_pixels,snapshot->pixels,FRAME_UI_BYTES);
    D3D12_RESOURCE_BARRIER b[2]={transition(texture,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST),transition(buffer,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET)};
    real_barrier(commands,2,b);
    D3D12_TEXTURE_COPY_LOCATION src={.pResource=upload,.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    src.PlacedFootprint.Footprint=(D3D12_SUBRESOURCE_FOOTPRINT){DXGI_FORMAT_B8G8R8A8_UNORM,FRAME_UI_WIDTH,FRAME_UI_HEIGHT,1,FRAME_UI_WIDTH*4};
    D3D12_TEXTURE_COPY_LOCATION dst={.pResource=texture,.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    ID3D12GraphicsCommandList_CopyTextureRegion(commands,&dst,0,0,0,&src,NULL);
    b[0]=transition(texture,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);real_barrier(commands,1,b);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv=ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtv_heap);
    ID3D12Device_CreateRenderTargetView(device,buffer,NULL,rtv);ID3D12GraphicsCommandList_OMSetRenderTargets(commands,1,&rtv,FALSE,NULL);
    D3D12_VIEWPORT viewport={0,0,(float)bd.Width,(float)bd.Height,0,1};ID3D12GraphicsCommandList_RSSetViewports(commands,1,&viewport);
    ID3D12GraphicsCommandList_SetGraphicsRootSignature(commands,root);ID3D12GraphicsCommandList_SetDescriptorHeaps(commands,1,&srv_heap);
    ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(commands,1,ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(srv_heap));
    ID3D12GraphicsCommandList_IASetPrimitiveTopology(commands,D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    float width=snapshot->panel_width,height=snapshot->panel_height;
    BOOL panel_overlap=snapshot->trainer_visible && (float)bd.Width-20-width<808;
    if(!panel_overlap && width>0 && width<=FRAME_UI_WIDTH && height>0 && height<=FRAME_UI_TAG_Y)quad((float)bd.Width-20-width,24,width,height,0,bd.Width,bd.Height);
    if(snapshot->trainer_visible) {
        float scale=(float)bd.Width/850;
        float sy=(float)bd.Height/490;if(sy<scale)scale=sy;if(scale>1)scale=1;
        float constants[8]={2*56*scale/bd.Width-1,1-2*24*scale/bd.Height,
            2*740*scale/bd.Width,-2*430*scale/bd.Height,0,512.0f/FRAME_UI_HEIGHT,740.0f/FRAME_UI_WIDTH,430.0f/FRAME_UI_HEIGHT};
        ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(commands,0,8,constants,0);
        D3D12_RECT clip={(LONG)(56*scale),(LONG)(24*scale),(LONG)(796*scale),(LONG)(454*scale)};
        ID3D12GraphicsCommandList_RSSetScissorRects(commands,1,&clip);
        ID3D12GraphicsCommandList_DrawInstanced(commands,3,1,0,0);
    }
    float tag[2]={snapshot->tag_x,snapshot->tag_y};BOOL tag_visible=snapshot->tag_visible;
    if(tag_visible && snapshot->tag_owner)tag_visible=GetTickCount64()-snapshot->tag_source_at<250 &&
        player_tag_sample(frame_tag_read,NULL,snapshot->tag_base,snapshot->tag_owner,tag);
    if(tag_visible && tag[0]>=0 && tag[0]<=1 && tag[1]>=0 && tag[1]<=1) {
        float x=tag[0]*bd.Width-150,y=tag[1]*bd.Height-26;
        if(x<0)x=0;if(x+300>bd.Width)x=bd.Width-300;if(y<0)y=0;
        quad(x,y,300,28,FRAME_UI_TAG_Y,bd.Width,bd.Height);
    }
    b[0]=transition(buffer,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);real_barrier(commands,1,b);
    if(FAILED(ID3D12GraphicsCommandList_Close(commands)))goto release;
    ID3D12CommandList *list=(ID3D12CommandList*)commands;real_execute(queue,1,&list);
    FrameSlot *s=current_slot;s->pending=TRUE;s->buffer=buffer;buffer=NULL;s->queue=queue;queue=NULL;
    hr=ID3D12CommandQueue_Signal(s->queue,fence,++s->value);
    if(FAILED(hr)) { s->unfenced=TRUE;poisoned=TRUE;shared_status(FRAME_UI_FAILED,hr);goto release; }
    if(frame_ui_lock(mutex,0)) { shared->status=FRAME_UI_DRAWING;shared->error=0;++shared->frames;ReleaseMutex(mutex); }
release:
    RELEASE(actual);RELEASE(queue);RELEASE(buffer);
done:
    ReleaseSRWLockExclusive(&draw_lock);
}
static HRESULT STDMETHODCALLTYPE hook_present(IDXGISwapChain *swap,UINT sync,UINT flags)
{ composite(swap,flags);return real_present(swap,sync,flags); }
static HRESULT STDMETHODCALLTYPE hook_present1(IDXGISwapChain1 *swap,UINT sync,UINT flags,const DXGI_PRESENT_PARAMETERS *params)
{ composite((IDXGISwapChain*)swap,flags);return real_present1(swap,sync,flags,params); }
static BOOL prepare_resize(void)
{
    InterlockedIncrement(&resizing);
    AcquireSRWLockExclusive(&draw_lock);BOOL ready=drain_frames();
    if(ready) {
        AcquireSRWLockExclusive(&tracking_lock);memset(recorded,0,sizeof(recorded));
        for(unsigned i=0;i<64;i++)RELEASE(submitted[i].queue);
        memset(submitted,0,sizeof(submitted));ReleaseSRWLockExclusive(&tracking_lock);
    }
    ReleaseSRWLockExclusive(&draw_lock);return ready;
}
static HRESULT STDMETHODCALLTYPE hook_resize(IDXGISwapChain *swap,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags)
{
    BOOL ready=prepare_resize();
    HRESULT hr=ready ? real_resize(swap,count,width,height,format,flags):DXGI_ERROR_DEVICE_HUNG;
    InterlockedDecrement(&resizing);return hr;
}
static HRESULT STDMETHODCALLTYPE hook_resize1(IDXGISwapChain3 *swap,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags,const UINT *nodes,IUnknown *const *queues)
{
    BOOL ready=prepare_resize();
    HRESULT hr=ready ? real_resize1(swap,count,width,height,format,flags,nodes,queues):DXGI_ERROR_DEVICE_HUNG;
    InterlockedDecrement(&resizing);return hr;
}

static DWORD WINAPI install(void *unused)
{
    (void)unused;
    AcquireSRWLockExclusive(&lifecycle_lock);install_state=1;
    /* Discover implementation addresses on an independent hidden DX12 device. */
    HWND window=NULL;IDXGIFactory4 *factory=NULL;ID3D12Device *probe=NULL;ID3D12CommandQueue *queue=NULL;
    ID3D12CommandAllocator *a=NULL;ID3D12GraphicsCommandList *list=NULL;ID3D12GraphicsCommandList7 *list7=NULL;IDXGISwapChain1 *swap=NULL;IDXGISwapChain3 *swap3=NULL;
    HRESULT hr=E_FAIL;
    for(unsigned i=0;i<100 && !connect_shared();i++)Sleep(50);
    if(!shared) { install_state=-1;ReleaseSRWLockExclusive(&lifecycle_lock);return 1; }
    HINSTANCE instance=GetModuleHandleW(NULL);WNDCLASSW wc={.lpfnWndProc=DefWindowProcW,.hInstance=instance,.lpszClassName=L"FH6MP.DX12.Probe"};RegisterClassW(&wc);
    window=CreateWindowExW(0,wc.lpszClassName,L"",WS_POPUP,0,0,32,32,NULL,NULL,instance,NULL);
    if(!window)goto end;
    hr=CreateDXGIFactory1(&IID_IDXGIFactory4,(void**)&factory);if(FAILED(hr))goto end;
    hr=D3D12CreateDevice(NULL,D3D_FEATURE_LEVEL_11_0,&IID_ID3D12Device,(void**)&probe);if(FAILED(hr))goto end;
    D3D12_COMMAND_QUEUE_DESC qd={.Type=D3D12_COMMAND_LIST_TYPE_DIRECT};hr=ID3D12Device_CreateCommandQueue(probe,&qd,&IID_ID3D12CommandQueue,(void**)&queue);if(FAILED(hr))goto end;
    DXGI_SWAP_CHAIN_DESC1 sd={.Width=32,.Height=32,.Format=DXGI_FORMAT_R8G8B8A8_UNORM,.SampleDesc={1,0},.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT,.BufferCount=2,.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD};
    hr=IDXGIFactory4_CreateSwapChainForHwnd(factory,(IUnknown*)queue,window,&sd,NULL,NULL,&swap);if(FAILED(hr))goto end;
    IUnknown *native=NULL;
    if(SUCCEEDED(IDXGISwapChain1_QueryInterface(swap,&native_interface,(void**)&native)) && native) {
        IDXGISwapChain1 *unwrapped=NULL;hr=IUnknown_QueryInterface(native,&IID_IDXGISwapChain1,(void**)&unwrapped);RELEASE(native);if(FAILED(hr))goto end;
        RELEASE(swap);swap=unwrapped;
    }
    hr=ID3D12Device_CreateCommandAllocator(probe,D3D12_COMMAND_LIST_TYPE_DIRECT,&IID_ID3D12CommandAllocator,(void**)&a);if(FAILED(hr))goto end;
    hr=ID3D12Device_CreateCommandList(probe,0,D3D12_COMMAND_LIST_TYPE_DIRECT,a,NULL,&IID_ID3D12GraphicsCommandList,(void**)&list);if(FAILED(hr))goto end;
    ID3D12GraphicsCommandList_QueryInterface(list,&IID_ID3D12GraphicsCommandList7,(void**)&list7);
    hr=IDXGISwapChain1_QueryInterface(swap,&IID_IDXGISwapChain3,(void **)&swap3);if(FAILED(hr))goto end;
    if(MH_Initialize()!=MH_OK) { hr=E_FAIL;goto end; }
    struct { void *target,*hook,*original; } hooks[]={
        {(void*)swap->lpVtbl->Present,(void*)hook_present,&real_present},
        {(void*)swap->lpVtbl->Present1,(void*)hook_present1,&real_present1},
        {(void*)swap->lpVtbl->ResizeBuffers,(void*)hook_resize,&real_resize},
        {(void*)swap3->lpVtbl->ResizeBuffers1,(void*)hook_resize1,&real_resize1},
        {(void*)queue->lpVtbl->ExecuteCommandLists,(void*)hook_execute,&real_execute},
        {(void*)list->lpVtbl->ResourceBarrier,(void*)hook_barrier,&real_barrier},
        {(void*)list->lpVtbl->Reset,(void*)hook_reset,&real_reset}};
    for(unsigned i=0;i<sizeof(hooks)/sizeof(*hooks);i++)if(MH_CreateHook(hooks[i].target,hooks[i].hook,hooks[i].original)!=MH_OK)goto hook_fail;
    if(list7 && MH_CreateHook((void*)list7->lpVtbl->Barrier,(void*)hook_enhanced,(void**)&real_enhanced)!=MH_OK)goto hook_fail;
    if(!disabled && MH_EnableHook(MH_ALL_HOOKS)!=MH_OK)goto hook_fail;
    shared_status(FRAME_UI_HOOKED,S_OK);hr=S_OK;goto end;
hook_fail:
    MH_DisableHook(MH_ALL_HOOKS);hr=E_FAIL;
end:
    if(FAILED(hr))shared_status(FRAME_UI_FAILED,hr);
    RELEASE(list7);RELEASE(list);RELEASE(a);RELEASE(swap3);RELEASE(swap);RELEASE(queue);RELEASE(probe);RELEASE(factory);if(window)DestroyWindow(window);
    install_state=FAILED(hr) ? -1:2;
    ReleaseSRWLockExclusive(&lifecycle_lock);return FAILED(hr);
}
/* Called only on an independent control thread, never from a render callback.
 * Retire hooks without unloading code or freeing potentially retained GPU data. */
__declspec(dllexport) DWORD WINAPI FrameRendererDisable(void *unused)
{
    (void)unused;AcquireSRWLockExclusive(&lifecycle_lock);InterlockedExchange(&disabled,1);
    AcquireSRWLockExclusive(&draw_lock);BOOL ready=drain_frames();ReleaseSRWLockExclusive(&draw_lock);
    MH_STATUS result=MH_DisableHook(MH_ALL_HOOKS);
    ReleaseSRWLockExclusive(&lifecycle_lock);
    return !ready ? ERROR_TIMEOUT:result==MH_ERROR_NOT_INITIALIZED ? 0:(DWORD)result;
}
/* A renderer can be resident but retired by a different helper build.
 * LoadLibrary does not rerun DllMain for it; explicitly resume its hooks. */
__declspec(dllexport) DWORD WINAPI FrameRendererEnable(void *unused)
{
    (void)unused;AcquireSRWLockExclusive(&lifecycle_lock);
    ULONGLONG until=GetTickCount64()+5000;
    while(!install_state && GetTickCount64()<until) {
        ReleaseSRWLockExclusive(&lifecycle_lock);Sleep(10);AcquireSRWLockExclusive(&lifecycle_lock);
    }
    if(install_state!=2 || poisoned) { ReleaseSRWLockExclusive(&lifecycle_lock);return ERROR_NOT_READY; }
    InterlockedExchange(&disabled,1);
    AcquireSRWLockExclusive(&draw_lock);have_snapshot=FALSE;ReleaseSRWLockExclusive(&draw_lock);
    MH_STATUS result=MH_EnableHook(MH_ALL_HOOKS);
    if(result==MH_OK) { InterlockedExchange(&disabled,0);shared_status(FRAME_UI_HOOKED,S_OK); }
    ReleaseSRWLockExclusive(&lifecycle_lock);return (DWORD)result;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,void *reserved)
{
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(instance);HANDLE thread=CreateThread(NULL,0,install,NULL,0,NULL);if(thread)CloseHandle(thread); }
    return TRUE;
}
