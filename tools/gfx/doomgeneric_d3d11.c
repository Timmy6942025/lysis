// doomgeneric_d3d11.c — doomgeneric backend that presents the 640x400 Doom framebuffer
// through D3D11: a dynamic B8G8R8A8_UNORM texture updated from DG_ScreenBuffer every frame
// and drawn as a fullscreen textured quad into the swapchain backbuffer. Under lysis the
// d3d11.dll imports are routed to DXVK (dxvk_d3d11.dll) -> MoltenVK; on Windows it runs on
// the native D3D11 runtime.
//
// Prints one DOOMFRAME line per second of game time (frame count, centre pixel of the game
// framebuffer, fps x 100) and a DOOMREADBACK line after copying the presented backbuffer
// back to a staging texture, so the rendered output can be verified headlessly.
#include "doomkeys.h"
#include "doomgeneric.h"
#include "d3d11_tri_shaders.h"

#include <stdio.h>
#include <windows.h>

typedef struct { unsigned int Data1; unsigned short Data2; unsigned short Data3; unsigned char Data4[8]; } Guid;
typedef struct { unsigned int Width, Height, Num, Den, Format, Scanline, Scaling; } DxgiModeDesc;
typedef struct { unsigned int Count, Quality; } DxgiSampleDesc;
typedef struct {
    DxgiModeDesc BufferDesc;
    DxgiSampleDesc SampleDesc;
    unsigned int BufferUsage;
    unsigned int BufferCount;
    void *OutputWindow;
    int Windowed;
    unsigned int SwapEffect;
    unsigned int Flags;
} DxgiSwapChainDesc;
typedef struct {
    unsigned int Width, Height, MipLevels, ArraySize, Format;
    unsigned int SampleCount, SampleQuality;
    unsigned int Usage, BindFlags, CPUAccessFlags, MiscFlags;
} Tex2DDesc;
typedef struct {
    const char *SemanticName;
    unsigned int SemanticIndex, Format, InputSlot, AlignedByteOffset;
    unsigned int InputSlotClass, InstanceDataStepRate;
} InputElementDesc;
typedef struct {
    unsigned int ByteWidth, Usage, BindFlags, CPUAccessFlags, MiscFlags, StructureByteStride;
} BufferDesc;
typedef struct { const void *pSysMem; unsigned int SysMemPitch, SysMemSlicePitch; } SubresourceData;
typedef struct {
    unsigned int Filter, AddressU, AddressV, AddressW;
    float MipLODBias;
    unsigned int MaxAnisotropy, ComparisonFunc;
    float BorderColor[4];
    float MinLOD, MaxLOD;
} SamplerDesc;
typedef struct {
    unsigned int DepthEnable, DepthWriteMask, DepthFunc, StencilEnable;
    unsigned char StencilReadMask, StencilWriteMask, Pad0, Pad1;
    unsigned int FrontFail, FrontDepthFail, FrontPass, FrontFunc;
    unsigned int BackFail, BackDepthFail, BackPass, BackFunc;
} DepthStencilDesc;
typedef struct {
    unsigned int FillMode, CullMode, FrontCounterClockwise;
    int DepthBias;
    float DepthBiasClamp, SlopeScaledDepthBias;
    unsigned int DepthClipEnable, ScissorEnable, MultisampleEnable, AntialiasedLineEnable;
} RasterizerDesc;
typedef struct { void *pData; unsigned int RowPitch, DepthPitch; } MappedSubresource;

__declspec(dllimport) int D3D11CreateDeviceAndSwapChain(
    void *adapter, unsigned int driver_type, void *software, unsigned int flags,
    const unsigned int *feature_levels, unsigned int num_levels, unsigned int sdk_version,
    const DxgiSwapChainDesc *swap_desc, void **swap_chain, void **device,
    unsigned int *feature_level, void **context);

typedef long (*FnGetBuffer)(void *, unsigned, const Guid *, void **);
typedef void (*FnGetDesc)(void *, void *);
typedef long (*FnCreateRTV)(void *, void *, const void *, void **);
typedef long (*FnCreateSRV)(void *, void *, const void *, void **);
typedef long (*FnCreateDSV)(void *, void *, const void *, void **);
typedef void (*FnClearDSV)(void *, void *, unsigned, float, unsigned char);
typedef long (*FnCreateTex2D)(void *, const void *, const void *, void **);
typedef long (*FnCreateVS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreatePS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreateLayout)(void *, const void *, unsigned, const void *, unsigned long long, void **);
typedef long (*FnCreateBuf)(void *, const void *, const void *, void **);
typedef long (*FnCreateSampler)(void *, const void *, void **);
typedef long (*FnCreateRaster)(void *, const void *, void **);
typedef long (*FnCreateDSS)(void *, const void *, void **);
typedef void (*FnClearRTV)(void *, void *, const float *);
typedef void (*FnCopyRes)(void *, void *, void *);
typedef long (*FnMap)(void *, void *, unsigned, unsigned, unsigned, void *);
typedef void (*FnUnmap)(void *, void *, unsigned);
typedef long (*FnPresent)(void *, unsigned, unsigned);
typedef void (*FnSetInputLayout)(void *, void *);
typedef void (*FnIASetVB)(void *, unsigned, unsigned, void **, const unsigned *, const unsigned *);
typedef void (*FnIASetIB)(void *, void *, unsigned, unsigned);
typedef void (*FnSetTopology)(void *, unsigned);
typedef void (*FnVSSetShader)(void *, void *, void **, unsigned);
typedef void (*FnPSSetShader)(void *, void *, void **, unsigned);
typedef void (*FnVSSetCB)(void *, unsigned, unsigned, void **);
typedef void (*FnPSSetSRV)(void *, unsigned, unsigned, void **);
typedef void (*FnPSSetSamplers)(void *, unsigned, unsigned, void **);
typedef void (*FnDrawIndexed)(void *, unsigned, unsigned, int);
typedef void (*FnOMSetRT)(void *, unsigned, void **, void *);
typedef void (*FnOMSetDSS)(void *, void *, unsigned);
typedef void (*FnRSSetState)(void *, void *);
typedef void (*FnRSSetViewports)(void *, unsigned, const void *);
typedef void (*FnRSSetScissorRects)(void *, unsigned, const void *);

static void *vfn(void *obj, unsigned idx) { return ((void ***)obj)[0][idx]; }

static const Guid IID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}
};

typedef struct { float x, y, z; float u, v; float r, g, b, a; } QuadVertex;

static HWND s_Hwnd = 0;
static void *s_Swap = 0, *s_Dev = 0, *s_Ctx = 0;
static void *s_Back = 0, *s_Rtv = 0, *s_Depth = 0, *s_Dsv = 0;
static void *s_Tex = 0, *s_Srv = 0, *s_Sampler = 0;
static void *s_Vs = 0, *s_Ps = 0, *s_Layout = 0, *s_Vb = 0, *s_Ib = 0, *s_Cb = 0;
static void *s_Rs = 0, *s_Dss = 0, *s_Staging = 0;
static unsigned int s_Stride = sizeof(QuadVertex), s_Offset = 0;
static unsigned int s_BbW = DOOMGENERIC_RESX, s_BbH = DOOMGENERIC_RESY;
static int s_Frames = 0;
static int s_LastReport = 0;
static LARGE_INTEGER s_Freq, s_T0, s_LastT;
static long long s_DrawTicks = 0;
static long long s_MapTicks = 0;
static long long s_PresentTicks = 0;
static long long s_SleepTicks = 0;
static int s_SleepCalls = 0;
static int s_TickCalls = 0;
static int s_KeyCalls = 0;
static long long s_LastFrameT = 0;

#define KEYQUEUE_SIZE 16
static unsigned short s_KeyQueue[KEYQUEUE_SIZE];
static unsigned int s_KeyQueueWriteIndex = 0;
static unsigned int s_KeyQueueReadIndex = 0;

static unsigned char convertToDoomKey(unsigned char key)
{
    switch (key)
    {
    case VK_RETURN: key = KEY_ENTER; break;
    case VK_ESCAPE: key = KEY_ESCAPE; break;
    case VK_LEFT: key = KEY_LEFTARROW; break;
    case VK_RIGHT: key = KEY_RIGHTARROW; break;
    case VK_UP: key = KEY_UPARROW; break;
    case VK_DOWN: key = KEY_DOWNARROW; break;
    case VK_CONTROL: key = KEY_FIRE; break;
    case VK_SPACE: key = KEY_USE; break;
    case VK_SHIFT: key = KEY_RSHIFT; break;
    default: key = tolower(key); break;
    }
    return key;
}

static void addKeyToQueue(int pressed, unsigned char keyCode)
{
    unsigned char key = convertToDoomKey(keyCode);
    unsigned short keyData = (unsigned short)((pressed << 8) | key);
    s_KeyQueue[s_KeyQueueWriteIndex] = keyData;
    s_KeyQueueWriteIndex++;
    s_KeyQueueWriteIndex %= KEYQUEUE_SIZE;
}

static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CLOSE:
        PostQuitMessage(0);
        ExitProcess(0);
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        ExitProcess(0);
        break;
    case WM_KEYDOWN:
        addKeyToQueue(1, (unsigned char)wParam);
        break;
    case WM_KEYUP:
        addKeyToQueue(0, (unsigned char)wParam);
        break;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    return 0;
}

static void zero_mem(void *p, unsigned long n)
{
    unsigned char *b = (unsigned char *)p;
    for (unsigned long i = 0; i < n; i++) b[i] = 0;
}

static void die(const char *what, long rc)
{
    printf("DOOMD3D11 FAIL %s rc=%x\n", what, (unsigned)rc);
    fflush(stdout);
    ExitProcess(1);
}

void DG_Init(void)
{
    WNDCLASSEXA wc;
    zero_mem(&wc, sizeof(wc));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = wndProc;
    wc.lpszClassName = "DoomD3D11WindowClass";
    if (!RegisterClassExA(&wc)) die("RegisterClassExA", 0);

    RECT rect;
    rect.left = 0; rect.top = 0;
    rect.right = DOOMGENERIC_RESX; rect.bottom = DOOMGENERIC_RESY;
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    s_Hwnd = CreateWindowExA(0, "DoomD3D11WindowClass", "Doom", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                             0, 0, 0, 0);
    if (!s_Hwnd) die("CreateWindowExA", 0);
    ShowWindow(s_Hwnd, SW_SHOW);

    DxgiSwapChainDesc sd;
    zero_mem(&sd, sizeof(sd));
    sd.BufferDesc.Width = DOOMGENERIC_RESX;
    sd.BufferDesc.Height = DOOMGENERIC_RESY;
    sd.BufferDesc.Format = 87; // DXGI_FORMAT_B8G8R8A8_UNORM
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = 0x20; // DXGI_USAGE_RENDER_TARGET_OUTPUT
    sd.BufferCount = 2;
    sd.OutputWindow = s_Hwnd;
    sd.Windowed = 1;
    sd.SwapEffect = 1; // DXGI_SWAP_EFFECT_DISCARD
    unsigned int levels[2];
    levels[0] = 0xb000;
    levels[1] = 0xb100;
    unsigned int fl = 0;
    long rc = D3D11CreateDeviceAndSwapChain(0, 1, 0, 0, levels, 2, 7, &sd, &s_Swap, &s_Dev, &fl, &s_Ctx);
    if (rc != 0 || !s_Swap || !s_Dev || !s_Ctx) die("D3D11CreateDeviceAndSwapChain", rc);

    rc = ((FnGetBuffer)vfn(s_Swap, 9))(s_Swap, 0, &IID_ID3D11Texture2D, &s_Back);
    if (rc != 0 || !s_Back) die("GetBuffer", rc);
    Tex2DDesc bbd;
    zero_mem(&bbd, sizeof(bbd));
    ((FnGetDesc)vfn(s_Back, 10))(s_Back, &bbd);
    s_BbW = bbd.Width;
    s_BbH = bbd.Height;
    printf("DOOMD3D11 backbuffer %ux%u fmt=%u\n", s_BbW, s_BbH, bbd.Format);
    fflush(stdout);
    rc = ((FnCreateRTV)vfn(s_Dev, 9))(s_Dev, s_Back, 0, &s_Rtv);
    if (rc != 0 || !s_Rtv) die("CreateRenderTargetView", rc);

    Tex2DDesc dd;
    zero_mem(&dd, sizeof(dd));
    dd.Width = s_BbW;
    dd.Height = s_BbH;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = 40; // DXGI_FORMAT_D32_FLOAT
    dd.SampleCount = 1;
    dd.BindFlags = 0x40; // D3D11_BIND_DEPTH_STENCIL
    rc = ((FnCreateTex2D)vfn(s_Dev, 5))(s_Dev, &dd, 0, &s_Depth);
    if (rc != 0 || !s_Depth) die("CreateTexture2D(depth)", rc);
    rc = ((FnCreateDSV)vfn(s_Dev, 10))(s_Dev, s_Depth, 0, &s_Dsv);
    if (rc != 0 || !s_Dsv) die("CreateDepthStencilView", rc);

    Tex2DDesc td;
    zero_mem(&td, sizeof(td));
    td.Width = DOOMGENERIC_RESX / 2;
    td.Height = DOOMGENERIC_RESY / 2;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = 87;
    td.SampleCount = 1;
    td.Usage = 2; // D3D11_USAGE_DYNAMIC
    td.BindFlags = 8; // D3D11_BIND_SHADER_RESOURCE
    td.CPUAccessFlags = 0x10000; // D3D11_CPU_ACCESS_WRITE
    rc = ((FnCreateTex2D)vfn(s_Dev, 5))(s_Dev, &td, 0, &s_Tex);
    if (rc != 0 || !s_Tex) die("CreateTexture2D(screen)", rc);
    rc = ((FnCreateSRV)vfn(s_Dev, 7))(s_Dev, s_Tex, 0, &s_Srv);
    if (rc != 0 || !s_Srv) die("CreateShaderResourceView", rc);

    Tex2DDesc stg;
    zero_mem(&stg, sizeof(stg));
    stg.Width = s_BbW;
    stg.Height = s_BbH;
    stg.MipLevels = 1;
    stg.ArraySize = 1;
    stg.Format = 87;
    stg.SampleCount = 1;
    stg.Usage = 3; // D3D11_USAGE_STAGING
    stg.CPUAccessFlags = 0x20000; // D3D11_CPU_ACCESS_READ
    rc = ((FnCreateTex2D)vfn(s_Dev, 5))(s_Dev, &stg, 0, &s_Staging);
    if (rc != 0 || !s_Staging) die("CreateTexture2D(staging)", rc);

    SamplerDesc smd;
    zero_mem(&smd, sizeof(smd));
    smd.Filter = 0; // D3D11_FILTER_MIN_MAG_MIP_POINT
    smd.AddressU = 3; smd.AddressV = 3; smd.AddressW = 3; // CLAMP
    smd.MaxAnisotropy = 1;
    smd.ComparisonFunc = 1;
    smd.MinLOD = 0.0f;
    smd.MaxLOD = 3.402823466e+38f;
    rc = ((FnCreateSampler)vfn(s_Dev, 23))(s_Dev, &smd, &s_Sampler);
    if (rc != 0 || !s_Sampler) die("CreateSamplerState", rc);

    RasterizerDesc rsd;
    zero_mem(&rsd, sizeof(rsd));
    rsd.FillMode = 3; // SOLID
    rsd.CullMode = 1; // NONE
    rsd.DepthClipEnable = 1;
    rc = ((FnCreateRaster)vfn(s_Dev, 22))(s_Dev, &rsd, &s_Rs);
    if (rc != 0 || !s_Rs) die("CreateRasterizerState", rc);

    DepthStencilDesc dsd;
    zero_mem(&dsd, sizeof(dsd));
    dsd.DepthEnable = 1;
    dsd.DepthWriteMask = 1; // ALL
    dsd.DepthFunc = 2; // LESS
    dsd.StencilEnable = 0;
    dsd.StencilReadMask = 0xff;
    dsd.StencilWriteMask = 0xff;
    rc = ((FnCreateDSS)vfn(s_Dev, 21))(s_Dev, &dsd, &s_Dss);
    if (rc != 0 || !s_Dss) die("CreateDepthStencilState", rc);

    rc = ((FnCreateVS)vfn(s_Dev, 12))(s_Dev, D3D11_VertexShader, sizeof(D3D11_VertexShader), 0, &s_Vs);
    if (rc != 0 || !s_Vs) die("CreateVertexShader", rc);
    rc = ((FnCreatePS)vfn(s_Dev, 15))(s_Dev, D3D11_PixelShader_Textures, sizeof(D3D11_PixelShader_Textures), 0, &s_Ps);
    if (rc != 0 || !s_Ps) die("CreatePixelShader", rc);

    InputElementDesc el[3];
    zero_mem(el, sizeof(el));
    el[0].SemanticName = "POSITION"; el[0].Format = 6; el[0].AlignedByteOffset = 0;
    el[1].SemanticName = "TEXCOORD"; el[1].Format = 16; el[1].AlignedByteOffset = 12;
    el[2].SemanticName = "COLOR"; el[2].Format = 2; el[2].AlignedByteOffset = 20;
    rc = ((FnCreateLayout)vfn(s_Dev, 11))(s_Dev, el, 3, D3D11_VertexShader, sizeof(D3D11_VertexShader), &s_Layout);
    if (rc != 0 || !s_Layout) die("CreateInputLayout", rc);

    // Fullscreen quad in NDC: top-left, top-right, bottom-right, bottom-left. Texture v=0
    // is the top row of the Doom framebuffer, matching D3D's top-left texture origin.
    QuadVertex verts[4];
    verts[0].x = -1.0f; verts[0].y =  1.0f; verts[0].z = 0.0f; verts[0].u = 0.0f; verts[0].v = 0.0f;
    verts[1].x =  1.0f; verts[1].y =  1.0f; verts[1].z = 0.0f; verts[1].u = 1.0f; verts[1].v = 0.0f;
    verts[2].x =  1.0f; verts[2].y = -1.0f; verts[2].z = 0.0f; verts[2].u = 1.0f; verts[2].v = 1.0f;
    verts[3].x = -1.0f; verts[3].y = -1.0f; verts[3].z = 0.0f; verts[3].u = 0.0f; verts[3].v = 1.0f;
    for (int i = 0; i < 4; i++) { verts[i].r = 1.0f; verts[i].g = 1.0f; verts[i].b = 1.0f; verts[i].a = 1.0f; }
    unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };

    BufferDesc bd;
    zero_mem(&bd, sizeof(bd));
    bd.ByteWidth = sizeof(verts);
    bd.BindFlags = 1; // VERTEX_BUFFER
    SubresourceData sv;
    sv.pSysMem = verts; sv.SysMemPitch = 0; sv.SysMemSlicePitch = 0;
    rc = ((FnCreateBuf)vfn(s_Dev, 3))(s_Dev, &bd, &sv, &s_Vb);
    if (rc != 0 || !s_Vb) die("CreateVertexBuffer", rc);

    BufferDesc ibd;
    zero_mem(&ibd, sizeof(ibd));
    ibd.ByteWidth = sizeof(idx);
    ibd.BindFlags = 2; // INDEX_BUFFER
    SubresourceData sib;
    sib.pSysMem = idx; sib.SysMemPitch = 0; sib.SysMemSlicePitch = 0;
    rc = ((FnCreateBuf)vfn(s_Dev, 3))(s_Dev, &ibd, &sib, &s_Ib);
    if (rc != 0 || !s_Ib) die("CreateIndexBuffer", rc);

    // Constant buffer: identity model + identity projection (the quad is already in NDC).
    BufferDesc cbd;
    zero_mem(&cbd, sizeof(cbd));
    cbd.ByteWidth = 128;
    cbd.Usage = 2; // DYNAMIC
    cbd.BindFlags = 4; // CONSTANT_BUFFER
    cbd.CPUAccessFlags = 0x10000;
    rc = ((FnCreateBuf)vfn(s_Dev, 3))(s_Dev, &cbd, 0, &s_Cb);
    if (rc != 0 || !s_Cb) die("CreateConstantBuffer", rc);
    unsigned char mp[24];
    zero_mem(mp, sizeof(mp));
    if (((FnMap)vfn(s_Ctx, 14))(s_Ctx, s_Cb, 0, 4, 0, mp) == 0) {
        // Row-major identity model and projection matrices (the SDL2 vertex shader
        // multiplies the position by model then projectionAndView).
        static const float ident[32] = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        };
        float *dst = *(float **)mp;
        for (int i = 0; i < 32; i++) dst[i] = ident[i];
        ((FnUnmap)vfn(s_Ctx, 15))(s_Ctx, s_Cb, 0);
    }

    float viewport[6] = { 0.0f, 0.0f, (float)s_BbW, (float)s_BbH, 0.0f, 1.0f };
    int scissor[4] = { 0, 0, (int)s_BbW, (int)s_BbH };
    ((FnRSSetViewports)vfn(s_Ctx, 44))(s_Ctx, 1, viewport);
    ((FnRSSetScissorRects)vfn(s_Ctx, 45))(s_Ctx, 1, scissor);

    QueryPerformanceFrequency(&s_Freq);
    QueryPerformanceCounter(&s_T0);
    s_LastT = s_T0;
    s_LastFrameT = s_T0.QuadPart;
    zero_mem(s_KeyQueue, sizeof(s_KeyQueue));
    printf("DOOMD3D11 init ok %dx%d fl=%x\n", DOOMGENERIC_RESX, DOOMGENERIC_RESY, fl);
    fflush(stdout);
}

void DG_DrawFrame(void)
{
    LARGE_INTEGER tStart;
    QueryPerformanceCounter(&tStart);
    MSG msg;
    zero_mem(&msg, sizeof(msg));
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    // Upload the 640x400 BGRX framebuffer into the dynamic texture.
    LARGE_INTEGER tMap0, tMap1, tPres0, tPres1;
    QueryPerformanceCounter(&tMap0);
    unsigned char mp[24];
    zero_mem(mp, sizeof(mp));
    if (((FnMap)vfn(s_Ctx, 14))(s_Ctx, s_Tex, 0, 4, 0, mp) == 0) {
        // DG_ScreenBuffer is the 320x200 game image upscaled 2x2, so upload only the
        // 320x200 source pixels (even x, even y) and let the point sampler scale them.
        unsigned char *dst = *(unsigned char **)mp;
        unsigned int pitch = *(unsigned int *)(mp + 8);
        const unsigned long long *src = (const unsigned long long *)DG_ScreenBuffer;
        const int src_row_qwords = DOOMGENERIC_RESX / 2; // 640 pixels = 320 u64 per row
        const int w2 = DOOMGENERIC_RESX / 2;
        const int h2 = DOOMGENERIC_RESY / 2;
        for (int y = 0; y < h2; y++) {
            unsigned int *d = (unsigned int *)(dst + (unsigned long)y * pitch);
            const unsigned long long *s = src + (unsigned long)(y * 2) * src_row_qwords;
            for (int x = 0; x < w2; x++) d[x] = (unsigned int)s[x];
        }
        ((FnUnmap)vfn(s_Ctx, 15))(s_Ctx, s_Tex, 0);
    }
    QueryPerformanceCounter(&tMap1);
    s_MapTicks += tMap1.QuadPart - tMap0.QuadPart;

    float clear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    ((FnClearRTV)vfn(s_Ctx, 50))(s_Ctx, s_Rtv, clear);
    ((FnClearDSV)vfn(s_Ctx, 53))(s_Ctx, s_Dsv, 1, 1.0f, 0);
    ((FnOMSetRT)vfn(s_Ctx, 33))(s_Ctx, 1, &s_Rtv, s_Dsv);
    ((FnRSSetState)vfn(s_Ctx, 43))(s_Ctx, s_Rs);
    ((FnOMSetDSS)vfn(s_Ctx, 36))(s_Ctx, s_Dss, 0);
    ((FnSetInputLayout)vfn(s_Ctx, 17))(s_Ctx, s_Layout);
    ((FnIASetVB)vfn(s_Ctx, 18))(s_Ctx, 0, 1, &s_Vb, &s_Stride, &s_Offset);
    ((FnIASetIB)vfn(s_Ctx, 19))(s_Ctx, s_Ib, 57, 0);
    ((FnSetTopology)vfn(s_Ctx, 24))(s_Ctx, 4); // TRIANGLELIST
    ((FnVSSetShader)vfn(s_Ctx, 11))(s_Ctx, s_Vs, 0, 0);
    ((FnPSSetShader)vfn(s_Ctx, 9))(s_Ctx, s_Ps, 0, 0);
    ((FnPSSetSRV)vfn(s_Ctx, 8))(s_Ctx, 0, 1, &s_Srv);
    ((FnPSSetSamplers)vfn(s_Ctx, 10))(s_Ctx, 0, 1, &s_Sampler);
    ((FnVSSetCB)vfn(s_Ctx, 7))(s_Ctx, 0, 1, &s_Cb);
    ((FnDrawIndexed)vfn(s_Ctx, 12))(s_Ctx, 6, 0, 0);
    unsigned int readback_px = 0;
    int do_readback = (s_Frames + 1 - s_LastReport >= 35);
    if (do_readback) {
        // Read the centre pixel of the frame just rendered (before Present rotates the
        // backbuffer, whose contents are undefined afterwards under the DISCARD model).
        ((FnCopyRes)vfn(s_Ctx, 47))(s_Ctx, s_Staging, s_Back);
        unsigned char rmp[24];
        zero_mem(rmp, sizeof(rmp));
        if (((FnMap)vfn(s_Ctx, 14))(s_Ctx, s_Staging, 0, 1, 0, rmp) == 0) {
            unsigned char *p = *(unsigned char **)rmp;
            unsigned int pitch = *(unsigned int *)(rmp + 8);
            unsigned int *px = (unsigned int *)(p + (unsigned long)(s_BbH / 2) * pitch + (s_BbW / 2) * 4);
            readback_px = *px;
            ((FnUnmap)vfn(s_Ctx, 15))(s_Ctx, s_Staging, 0);
        }
    }
    QueryPerformanceCounter(&tPres0);
    ((FnPresent)vfn(s_Swap, 8))(s_Swap, 0, 0);
    QueryPerformanceCounter(&tPres1);
    s_PresentTicks += tPres1.QuadPart - tPres0.QuadPart;
    LARGE_INTEGER tEnd;
    QueryPerformanceCounter(&tEnd);
    s_DrawTicks += tEnd.QuadPart - tStart.QuadPart;

    s_Frames++;
    if (s_Frames - s_LastReport >= 35) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        long long dt = now.QuadPart - s_LastT.QuadPart;
        int df = s_Frames - s_LastReport;
        int fps_x100 = 0;
        if (dt > 0 && s_Freq.QuadPart > 0) fps_x100 = (int)((long long)df * 100 * s_Freq.QuadPart / dt);
        unsigned int center = ((unsigned int *)DG_ScreenBuffer)[(DOOMGENERIC_RESY / 2) * DOOMGENERIC_RESX + DOOMGENERIC_RESX / 2];
        long long draw_us = 0, frame_us = 0, map_us = 0, pres_us = 0, sleep_us = 0;
        if (s_Freq.QuadPart > 0) {
            draw_us = s_DrawTicks * 1000000 / (s_Freq.QuadPart * df);
            frame_us = (now.QuadPart - s_LastFrameT) * 1000000 / (s_Freq.QuadPart * df);
            map_us = s_MapTicks * 1000000 / (s_Freq.QuadPart * df);
            pres_us = s_PresentTicks * 1000000 / (s_Freq.QuadPart * df);
            sleep_us = s_SleepTicks * 1000000 / (s_Freq.QuadPart * df);
        }
        printf("DOOMFRAME %d px=%08x fps_x100=%d draw_us=%d frame_us=%d map_us=%d pres_us=%d sleep_us=%d sleeps=%d ticks=%d keys=%d\n", s_Frames, center, fps_x100, (int)draw_us, (int)frame_us, (int)map_us, (int)pres_us, (int)sleep_us, s_SleepCalls, s_TickCalls, s_KeyCalls);
        fflush(stdout);
        if (do_readback) {
            printf("DOOMREADBACK %d px=%08x game=%08x\n", s_Frames, readback_px, center);
            fflush(stdout);
        }
        s_LastReport = s_Frames;
        s_LastT = now;
        s_DrawTicks = 0;
        s_MapTicks = 0;
        s_PresentTicks = 0;
        s_SleepTicks = 0;
        s_SleepCalls = 0;
        s_TickCalls = 0;
        s_KeyCalls = 0;
        s_LastFrameT = now.QuadPart;
    }
}

void DG_SleepMs(uint32_t ms)
{
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    Sleep(ms);
    QueryPerformanceCounter(&b);
    s_SleepTicks += b.QuadPart - a.QuadPart;
    s_SleepCalls++;
}

uint32_t DG_GetTicksMs(void)
{
    s_TickCalls++;
    return GetTickCount();
}

int DG_GetKey(int *pressed, unsigned char *doomKey)
{
    s_KeyCalls++;
    if (s_KeyQueueReadIndex == s_KeyQueueWriteIndex)
    {
        return 0;
    }
    else
    {
        unsigned short keyData = s_KeyQueue[s_KeyQueueReadIndex];
        s_KeyQueueReadIndex++;
        s_KeyQueueReadIndex %= KEYQUEUE_SIZE;
        *pressed = keyData >> 8;
        *doomKey = keyData & 0xFF;
        return 1;
    }
}

void DG_SetWindowTitle(const char *title)
{
    if (s_Hwnd)
    {
        SetWindowTextA(s_Hwnd, title);
    }
}

int main(int argc, char **argv)
{
    doomgeneric_Create(argc, argv);
    for (int i = 0; ; i++)
    {
        doomgeneric_Tick();
    }
    return 0;
}
