// d3d11_tri.c — D3D11 shader/draw sample for the lysis DXVK routing path.
// Creates a vertex + pixel shader from precompiled DXBC, an input layout, a vertex buffer
// and a constant buffer, draws one triangle into the swapchain back buffer, then copies the
// result to a staging texture and prints the centre/corner pixels plus frame timing.
#include "d3d11_tri_shaders.h"

__declspec(dllimport) int printf(const char *, ...);
__declspec(dllimport) void ExitProcess(unsigned int);
__declspec(dllimport) void *CreateWindowExA(unsigned int, const char *, const char *, unsigned int, int, int, int, int, void *, void *, void *, void *);
__declspec(dllimport) int ShowWindow(void *, int);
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

__declspec(dllimport) int D3D11CreateDeviceAndSwapChain(
    void *adapter, unsigned int driver_type, void *software, unsigned int flags,
    const unsigned int *feature_levels, unsigned int num_levels, unsigned int sdk_version,
    const DxgiSwapChainDesc *swap_desc, void **swap_chain, void **device,
    unsigned int *feature_level, void **context);

typedef long (*FnGetBuffer)(void *, unsigned, const Guid *, void **);
typedef long (*FnCreateRTV)(void *, void *, const void *, void **);
typedef long (*FnCreateTex2D)(void *, const void *, const void *, void **);
typedef long (*FnCreateVS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreatePS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreateLayout)(void *, const void *, unsigned, const void *, unsigned long long, void **);
typedef long (*FnCreateBuf)(void *, const void *, const void *, void **);
typedef void (*FnClearRTV)(void *, void *, const float *);
typedef void (*FnCopyRes)(void *, void *, void *);
typedef long (*FnMap)(void *, void *, unsigned, unsigned, unsigned, void *);
typedef void (*FnUnmap)(void *, void *, unsigned);
typedef long (*FnPresent)(void *, unsigned, unsigned);
typedef void (*FnSetInputLayout)(void *, void *);
typedef void (*FnIASetVB)(void *, unsigned, unsigned, void **, const unsigned *, const unsigned *);
typedef void (*FnSetTopology)(void *, unsigned);
typedef void (*FnVSSetShader)(void *, void *, void **, unsigned);
typedef void (*FnPSSetShader)(void *, void *, void **, unsigned);
typedef void (*FnVSSetCB)(void *, unsigned, unsigned, void **);
typedef void (*FnDraw)(void *, unsigned, unsigned);
typedef void (*FnOMSetRT)(void *, unsigned, void **, void *);
typedef void (*FnRSSetViewports)(void *, unsigned, const void *);
typedef void (*FnRSSetScissorRects)(void *, unsigned, const void *);

static void *vfn(void *obj, unsigned idx) { return ((void ***)obj)[0][idx]; }

static const Guid IID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}
};

int _fltused = 1;

typedef struct { float x, y, z; float u, v; float r, g, b, a; } TriVertex;

void mainCRTStartup(void) {
    void *hwnd = CreateWindowExA(0, "lysis", "d3d11tri", 0x00CF0000u, 20, 20, 960, 540, 0, 0, 0, 0);
    ShowWindow(hwnd, 5);
    DxgiSwapChainDesc sd;
    unsigned char *sz = (unsigned char *)&sd;
    for (unsigned long i = 0; i < sizeof(sd); i++) sz[i] = 0;
    sd.BufferDesc.Width = 960;
    sd.BufferDesc.Height = 540;
    sd.BufferDesc.Format = 28;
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
    printf("D3D11CreateDeviceAndSwapChain rc=%x swap=%p dev=%p ctx=%p fl=%x\n",
           (unsigned)rc, swap, dev, ctx, fl);
    if (rc != 0 || !swap || !dev || !ctx) ExitProcess(1);

    void *back = 0;
    long gr = ((FnGetBuffer)vfn(swap, 9))(swap, 0, &IID_ID3D11Texture2D, &back);
    if (gr != 0 || !back) { printf("GetBuffer rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *rtv = 0;
    gr = ((FnCreateRTV)vfn(dev, 9))(dev, back, 0, &rtv);
    printf("RTV rc=%x rtv=%p\n", (unsigned)gr, rtv);
    if (gr != 0 || !rtv) ExitProcess(1);

    Tex2DDesc td;
    unsigned char *tz = (unsigned char *)&td;
    for (unsigned long i = 0; i < sizeof(td); i++) tz[i] = 0;
    td.Width = 960; td.Height = 540; td.MipLevels = 1; td.ArraySize = 1; td.Format = 28;
    td.SampleCount = 1; td.Usage = 3; td.CPUAccessFlags = 0x20000;
    void *staging = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &td, 0, &staging);
    if (gr != 0 || !staging) { printf("CreateTexture2D rc=%x\n", (unsigned)gr); ExitProcess(1); }

    void *vs = 0, *ps = 0, *layout = 0;
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_VertexShader, sizeof(D3D11_VertexShader), 0, &vs);
    printf("CreateVertexShader rc=%x vs=%p\n", (unsigned)gr, vs);
    if (gr != 0 || !vs) ExitProcess(1);
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_PixelShader_Colors, sizeof(D3D11_PixelShader_Colors), 0, &ps);
    printf("CreatePixelShader rc=%x ps=%p\n", (unsigned)gr, ps);
    if (gr != 0 || !ps) ExitProcess(1);

    InputElementDesc el[3];
    el[0].SemanticName = "POSITION"; el[0].SemanticIndex = 0; el[0].Format = 6; el[0].InputSlot = 0;
    el[0].AlignedByteOffset = 0; el[0].InputSlotClass = 0; el[0].InstanceDataStepRate = 0;
    el[1].SemanticName = "TEXCOORD"; el[1].SemanticIndex = 0; el[1].Format = 16; el[1].InputSlot = 0;
    el[1].AlignedByteOffset = 12; el[1].InputSlotClass = 0; el[1].InstanceDataStepRate = 0;
    el[2].SemanticName = "COLOR"; el[2].SemanticIndex = 0; el[2].Format = 2; el[2].InputSlot = 0;
    el[2].AlignedByteOffset = 20; el[2].InputSlotClass = 0; el[2].InstanceDataStepRate = 0;
    gr = ((FnCreateLayout)vfn(dev, 11))(dev, el, 3, D3D11_VertexShader, sizeof(D3D11_VertexShader), &layout);
    printf("CreateInputLayout rc=%x layout=%p\n", (unsigned)gr, layout);
    if (gr != 0 || !layout) ExitProcess(1);

    TriVertex verts[3];
    verts[0].x = -0.5f; verts[0].y = -0.5f; verts[0].z = 0.0f; verts[0].u = 0.0f; verts[0].v = 0.0f;
    verts[0].r = 1.0f; verts[0].g = 0.0f; verts[0].b = 0.0f; verts[0].a = 1.0f;
    verts[1].x = 0.0f; verts[1].y = 0.5f; verts[1].z = 0.0f; verts[1].u = 0.0f; verts[1].v = 1.0f;
    verts[1].r = 1.0f; verts[1].g = 0.0f; verts[1].b = 0.0f; verts[1].a = 1.0f;
    verts[2].x = 0.5f; verts[2].y = -0.5f; verts[2].z = 0.0f; verts[2].u = 1.0f; verts[2].v = 0.0f;
    verts[2].r = 1.0f; verts[2].g = 0.0f; verts[2].b = 0.0f; verts[2].a = 1.0f;
    BufferDesc bd;
    unsigned char *bz = (unsigned char *)&bd;
    for (unsigned long i = 0; i < sizeof(bd); i++) bz[i] = 0;
    bd.ByteWidth = sizeof(verts);
    bd.Usage = 0;
    bd.BindFlags = 1;
    SubresourceData sv;
    sv.pSysMem = verts; sv.SysMemPitch = 0; sv.SysMemSlicePitch = 0;
    void *vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &bd, &sv, &vb);
    printf("CreateVertexBuffer rc=%x vb=%p\n", (unsigned)gr, vb);
    if (gr != 0 || !vb) ExitProcess(1);

    float cbdata[32];
    for (int i = 0; i < 32; i++) cbdata[i] = 0.0f;
    cbdata[0] = 1.0f; cbdata[5] = 1.0f; cbdata[10] = 1.0f; cbdata[15] = 1.0f;
    cbdata[16] = 1.0f; cbdata[21] = 1.0f; cbdata[26] = 1.0f; cbdata[31] = 1.0f;
    BufferDesc cbd;
    unsigned char *cbz = (unsigned char *)&cbd;
    for (unsigned long i = 0; i < sizeof(cbd); i++) cbz[i] = 0;
    cbd.ByteWidth = sizeof(cbdata);
    cbd.Usage = 0;
    cbd.BindFlags = 4;
    SubresourceData scb;
    scb.pSysMem = cbdata; scb.SysMemPitch = 0; scb.SysMemSlicePitch = 0;
    void *cb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &cbd, &scb, &cb);
    printf("CreateConstantBuffer rc=%x cb=%p\n", (unsigned)gr, cb);
    if (gr != 0 || !cb) ExitProcess(1);

    unsigned int stride = sizeof(TriVertex), offset = 0;
    float viewport[6] = { 0.0f, 0.0f, 960.0f, 540.0f, 0.0f, 1.0f };
    int scissor[4] = { 0, 0, 960, 540 };
    ((FnRSSetViewports)vfn(ctx, 44))(ctx, 1, viewport);
    ((FnRSSetScissorRects)vfn(ctx, 45))(ctx, 1, scissor);
    float color[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
    const int frames = 120;
    unsigned last_center = 0, last_corner = 0;
    long long freq = 0, t0 = 0, t1 = 0;
    QueryPerformanceFrequency(&freq);
    for (int f = 0; f < 130; f++) {
        ((FnClearRTV)vfn(ctx, 50))(ctx, rtv, color);
        ((FnOMSetRT)vfn(ctx, 33))(ctx, 1, &rtv, 0);
        ((FnSetInputLayout)vfn(ctx, 17))(ctx, layout);
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 1, &vb, &stride, &offset);
        ((FnSetTopology)vfn(ctx, 24))(ctx, 4);
        ((FnVSSetShader)vfn(ctx, 11))(ctx, vs, 0, 0);
        ((FnPSSetShader)vfn(ctx, 9))(ctx, ps, 0, 0);
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &cb);
        ((FnDraw)vfn(ctx, 13))(ctx, 3, 0);
        ((FnCopyRes)vfn(ctx, 47))(ctx, staging, back);
        unsigned char mp[16];
        for (int i = 0; i < 16; i++) mp[i] = 0;
        long mr = 1;
        for (int tries = 0; tries < 100 && mr != 0; tries++)
            mr = ((FnMap)vfn(ctx, 14))(ctx, staging, 0, 1, 0, mp);
        if (mr == 0) {
            unsigned char *base = *(unsigned char **)mp;
            unsigned int pitch = *(unsigned int *)(mp + 8);
            unsigned char *c = base + 270 * pitch + 480 * 4;
            unsigned char *k = base + 10 * pitch + 10 * 4;
            last_center = ((unsigned)c[0] << 24) | ((unsigned)c[1] << 16) | ((unsigned)c[2] << 8) | c[3];
            last_corner = ((unsigned)k[0] << 24) | ((unsigned)k[1] << 16) | ((unsigned)k[2] << 8) | k[3];
            ((FnUnmap)vfn(ctx, 15))(ctx, staging, 0);
        }
        long pr = ((FnPresent)vfn(swap, 8))(swap, 0, 0);
        if (f == 0) printf("Present rc=%x\n", (unsigned)pr);
        if (f == 10) QueryPerformanceCounter(&t0);
        if (f == 129) QueryPerformanceCounter(&t1);
    }
    printf("PIXEL_CENTER %x\n", last_center);
    printf("PIXEL_CORNER %x\n", last_corner);
    double dt = (double)(t1 - t0) / (double)freq;
    double fps = (double)frames / dt;
    printf("FPSX100 %d frames=%d us=%d\n", (int)(fps * 100.0), frames, (int)(dt * 1000000.0));
    ExitProcess(0);
}
