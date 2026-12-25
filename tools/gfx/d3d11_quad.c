// d3d11_quad.c — minimal D3D11 fullscreen textured-quad sample (the doomgeneric D3D11
// backend's render path in isolation): 640x400 swapchain, 320x200 dynamic B8G8R8A8_UNORM
// texture, point sampler, SDL2 SM4_0_level_9_3 vertex/pixel shaders, readback of the
// centre pixel. Prints PIXEL_CENTER and FPSX100.
#include "d3d11_tri_shaders.h"

__declspec(dllimport) int printf(const char *, ...);
__declspec(dllimport) void ExitProcess(unsigned int);
__declspec(dllimport) void *CreateWindowExA(unsigned int, const char *, const char *, unsigned int, int, int, int, int, void *, void *, void *, void *);
__declspec(dllimport) int ShowWindow(void *, int);
__declspec(dllimport) int PeekMessageA(void *, void *, unsigned, unsigned, unsigned);
__declspec(dllimport) int QueryPerformanceCounter(long long *);
__declspec(dllimport) int QueryPerformanceFrequency(long long *);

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

__declspec(dllimport) int D3D11CreateDeviceAndSwapChain(
    void *adapter, unsigned int driver_type, void *software, unsigned int flags,
    const unsigned int *feature_levels, unsigned int num_levels, unsigned int sdk_version,
    const DxgiSwapChainDesc *swap_desc, void **swap_chain, void **device,
    unsigned int *feature_level, void **context);

typedef long (*FnGetBuffer)(void *, unsigned, const Guid *, void **);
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

int _fltused = 1;

static void zero_mem(void *p, unsigned long n) { unsigned char *b = (unsigned char *)p; for (unsigned long i = 0; i < n; i++) b[i] = 0; }

void mainCRTStartup(void) {
    void *hwnd = CreateWindowExA(0, "lysis", "d3d11quad", 0x00CF0000u, 20, 20, 640, 400, 0, 0, 0, 0);
    ShowWindow(hwnd, 5);
    DxgiSwapChainDesc sd;
    zero_mem(&sd, sizeof(sd));
    sd.BufferDesc.Width = 640;
    sd.BufferDesc.Height = 400;
    sd.BufferDesc.Format = 87;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = 0x20;
    sd.BufferCount = 2;
    sd.OutputWindow = hwnd;
    sd.Windowed = 1;
    sd.SwapEffect = 1;
    unsigned int levels[2];
    levels[0] = 0xb000;
    levels[1] = 0xb100;
    void *swap = 0, *dev = 0, *ctx = 0;
    unsigned int fl = 0;
    int rc = D3D11CreateDeviceAndSwapChain(0, 1, 0, 0, levels, 2, 7, &sd, &swap, &dev, &fl, &ctx);
    printf("Create rc=%x swap=%p dev=%p ctx=%p fl=%x\n", (unsigned)rc, swap, dev, ctx, fl);
    if (rc != 0 || !swap || !dev || !ctx) ExitProcess(1);

    void *back = 0;
    long gr = ((FnGetBuffer)vfn(swap, 9))(swap, 0, &IID_ID3D11Texture2D, &back);
    if (gr != 0 || !back) { printf("GetBuffer rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *rtv = 0;
    gr = ((FnCreateRTV)vfn(dev, 9))(dev, back, 0, &rtv);
    if (gr != 0 || !rtv) { printf("RTV rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // 320x200 static B8G8R8A8_UNORM texture filled with green.
    static unsigned int green[320 * 200];
    for (int i = 0; i < 320 * 200; i++) green[i] = 0xff00ff00u;
    Tex2DDesc td;
    zero_mem(&td, sizeof(td));
    td.Width = 320; td.Height = 200; td.MipLevels = 1; td.ArraySize = 1; td.Format = 87;
    td.SampleCount = 1; td.Usage = 0; td.BindFlags = 8;
    SubresourceData stex; stex.pSysMem = green; stex.SysMemPitch = 320 * 4; stex.SysMemSlicePitch = 0;
    void *tex = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &td, &stex, &tex);
    if (gr != 0 || !tex) { printf("CreateTex2D rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *srv = 0;
    gr = ((FnCreateSRV)vfn(dev, 7))(dev, tex, 0, &srv);
    if (gr != 0 || !srv) { printf("CreateSRV rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Depth buffer 640x400 D32_FLOAT + DSV.
    Tex2DDesc dd;
    zero_mem(&dd, sizeof(dd));
    dd.Width = 640; dd.Height = 400; dd.MipLevels = 1; dd.ArraySize = 1; dd.Format = 40;
    dd.SampleCount = 1; dd.Usage = 0; dd.BindFlags = 0x40;
    void *depth = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &dd, 0, &depth);
    if (gr != 0 || !depth) { printf("CreateDepth rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *dsv = 0;
    gr = ((FnCreateDSV)vfn(dev, 10))(dev, depth, 0, &dsv);
    if (gr != 0 || !dsv) { printf("CreateDSV rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Staging texture 640x400 for readback.
    Tex2DDesc stg;
    zero_mem(&stg, sizeof(stg));
    stg.Width = 640; stg.Height = 400; stg.MipLevels = 1; stg.ArraySize = 1; stg.Format = 87;
    stg.SampleCount = 1; stg.Usage = 3; stg.CPUAccessFlags = 0x20000;
    void *staging = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &stg, 0, &staging);
    if (gr != 0 || !staging) { printf("CreateStaging rc=%x\n", (unsigned)gr); ExitProcess(1); }

    SamplerDesc smd;
    zero_mem(&smd, sizeof(smd));
    smd.Filter = 0; smd.AddressU = 3; smd.AddressV = 3; smd.AddressW = 3;
    smd.MaxAnisotropy = 1; smd.ComparisonFunc = 1; smd.MinLOD = 0.0f; smd.MaxLOD = 3.402823466e+38f;
    void *sampler = 0;
    gr = ((FnCreateSampler)vfn(dev, 23))(dev, &smd, &sampler);
    if (gr != 0 || !sampler) { printf("CreateSampler rc=%x\n", (unsigned)gr); ExitProcess(1); }

    RasterizerDesc rsd;
    zero_mem(&rsd, sizeof(rsd));
    rsd.FillMode = 3; rsd.CullMode = 1; rsd.DepthClipEnable = 1;
    void *rs = 0;
    gr = ((FnCreateRaster)vfn(dev, 22))(dev, &rsd, &rs);
    if (gr != 0 || !rs) { printf("CreateRaster rc=%x\n", (unsigned)gr); ExitProcess(1); }

    DepthStencilDesc dsd;
    zero_mem(&dsd, sizeof(dsd));
    dsd.DepthEnable = 1; dsd.DepthWriteMask = 1; dsd.DepthFunc = 2; dsd.StencilEnable = 0;
    dsd.StencilReadMask = 0xff; dsd.StencilWriteMask = 0xff;
    void *dss = 0;
    gr = ((FnCreateDSS)vfn(dev, 21))(dev, &dsd, &dss);
    if (gr != 0 || !dss) { printf("CreateDSS rc=%x\n", (unsigned)gr); ExitProcess(1); }

    void *vs = 0, *ps = 0, *layout = 0;
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_VertexShader, sizeof(D3D11_VertexShader), 0, &vs);
    if (gr != 0 || !vs) { printf("CreateVS rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_PixelShader_Textures, sizeof(D3D11_PixelShader_Textures), 0, &ps);
    if (gr != 0 || !ps) { printf("CreatePS rc=%x\n", (unsigned)gr); ExitProcess(1); }
    InputElementDesc el[3];
    zero_mem(el, sizeof(el));
    el[0].SemanticName = "POSITION"; el[0].Format = 6; el[0].AlignedByteOffset = 0;
    el[1].SemanticName = "TEXCOORD"; el[1].Format = 16; el[1].AlignedByteOffset = 12;
    el[2].SemanticName = "COLOR"; el[2].Format = 2; el[2].AlignedByteOffset = 20;
    gr = ((FnCreateLayout)vfn(dev, 11))(dev, el, 3, D3D11_VertexShader, sizeof(D3D11_VertexShader), &layout);
    if (gr != 0 || !layout) { printf("CreateLayout rc=%x\n", (unsigned)gr); ExitProcess(1); }

    QuadVertex verts[4];
    verts[0].x = -1.0f; verts[0].y =  1.0f; verts[0].z = 0.0f; verts[0].u = 0.0f; verts[0].v = 0.0f;
    verts[1].x =  1.0f; verts[1].y =  1.0f; verts[1].z = 0.0f; verts[1].u = 1.0f; verts[1].v = 0.0f;
    verts[2].x =  1.0f; verts[2].y = -1.0f; verts[2].z = 0.0f; verts[2].u = 1.0f; verts[2].v = 1.0f;
    verts[3].x = -1.0f; verts[3].y = -1.0f; verts[3].z = 0.0f; verts[3].u = 0.0f; verts[3].v = 1.0f;
    for (int i = 0; i < 4; i++) { verts[i].r = 1.0f; verts[i].g = 1.0f; verts[i].b = 1.0f; verts[i].a = 1.0f; }
    unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };

    BufferDesc bd;
    zero_mem(&bd, sizeof(bd));
    bd.ByteWidth = sizeof(verts); bd.BindFlags = 1;
    SubresourceData sv; sv.pSysMem = verts; sv.SysMemPitch = 0; sv.SysMemSlicePitch = 0;
    void *vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &bd, &sv, &vb);
    if (gr != 0 || !vb) { printf("CreateVB rc=%x\n", (unsigned)gr); ExitProcess(1); }
    BufferDesc ibd;
    zero_mem(&ibd, sizeof(ibd));
    ibd.ByteWidth = sizeof(idx); ibd.BindFlags = 2;
    SubresourceData sib; sib.pSysMem = idx; sib.SysMemPitch = 0; sib.SysMemSlicePitch = 0;
    void *ib = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &ibd, &sib, &ib);
    if (gr != 0 || !ib) { printf("CreateIB rc=%x\n", (unsigned)gr); ExitProcess(1); }
    BufferDesc cbd;
    zero_mem(&cbd, sizeof(cbd));
    cbd.ByteWidth = 128; cbd.Usage = 2; cbd.BindFlags = 4; cbd.CPUAccessFlags = 0x10000;
    void *cb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &cbd, 0, &cb);
    if (gr != 0 || !cb) { printf("CreateCB rc=%x\n", (unsigned)gr); ExitProcess(1); }

    unsigned int stride = sizeof(QuadVertex), offset = 0;
    float viewport[6] = { 0.0f, 0.0f, 640.0f, 400.0f, 0.0f, 1.0f };
    int scissor[4] = { 0, 0, 640, 400 };
    ((FnRSSetViewports)vfn(ctx, 44))(ctx, 1, viewport);
    ((FnRSSetScissorRects)vfn(ctx, 45))(ctx, 1, scissor);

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
    unsigned char mp[24];
    zero_mem(mp, sizeof(mp));
    if (((FnMap)vfn(ctx, 14))(ctx, cb, 0, 4, 0, mp) == 0) {
        float *dst = *(float **)mp;
        for (int i = 0; i < 32; i++) dst[i] = ident[i];
        ((FnUnmap)vfn(ctx, 15))(ctx, cb, 0);
    }

    long long freq = 0, t0 = 0, t1 = 0;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    unsigned int last_center = 0;
    const int frames = 60;
    for (int f = 0; f < frames + 10; f++) {
        zero_mem(mp, sizeof(mp));
        if (((FnMap)vfn(ctx, 14))(ctx, cb, 0, 4, 0, mp) == 0) {
            float *dst = *(float **)mp;
            for (int i = 0; i < 32; i++) dst[i] = ident[i];
            ((FnUnmap)vfn(ctx, 15))(ctx, cb, 0);
        }
        float clear[4] = { 1.0f, 0.0f, 1.0f, 1.0f };
        ((FnClearRTV)vfn(ctx, 50))(ctx, rtv, clear);
        ((FnClearDSV)vfn(ctx, 53))(ctx, dsv, 1, 1.0f, 0);
        ((FnOMSetRT)vfn(ctx, 33))(ctx, 1, &rtv, dsv);
        ((FnRSSetState)vfn(ctx, 43))(ctx, rs);
        ((FnOMSetDSS)vfn(ctx, 36))(ctx, dss, 0);
        ((FnSetInputLayout)vfn(ctx, 17))(ctx, layout);
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 1, &vb, &stride, &offset);
        ((FnIASetIB)vfn(ctx, 19))(ctx, ib, 57, 0);
        ((FnSetTopology)vfn(ctx, 24))(ctx, 4);
        ((FnVSSetShader)vfn(ctx, 11))(ctx, vs, 0, 0);
        ((FnPSSetShader)vfn(ctx, 9))(ctx, ps, 0, 0);
        ((FnPSSetSRV)vfn(ctx, 8))(ctx, 0, 1, &srv);
        ((FnPSSetSamplers)vfn(ctx, 10))(ctx, 0, 1, &sampler);
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &cb);
        ((FnDrawIndexed)vfn(ctx, 12))(ctx, 6, 0, 0);
        if (f == frames) {
            ((FnCopyRes)vfn(ctx, 47))(ctx, staging, back);
            unsigned char rmp[24];
            zero_mem(rmp, sizeof(rmp));
            if (((FnMap)vfn(ctx, 14))(ctx, staging, 0, 1, 0, rmp) == 0) {
                unsigned char *p = *(unsigned char **)rmp;
                unsigned int pitch = *(unsigned int *)(rmp + 8);
                last_center = *(unsigned int *)(p + 200ul * pitch + 320ul * 4);
                unsigned int corner = *(unsigned int *)(p + 10ul * pitch + 10ul * 4);
                printf("PIXEL_CENTER %x\n", last_center);
                printf("PIXEL_CORNER %x\n", corner);
                ((FnUnmap)vfn(ctx, 15))(ctx, staging, 0);
            }
        }
        ((FnPresent)vfn(swap, 8))(swap, 0, 0);
    }
    QueryPerformanceCounter(&t1);
    double dt = (double)(t1 - t0) / (double)freq;
    printf("FPSX100 %d frames=%d us=%d\n", (int)(frames / dt * 100.0), frames, (int)(dt * 1000000.0));
    ExitProcess(0);
}
