// d3d11_bench.c — heavier D3D11 sample for the lysis DXVK routing path.
// Renders 512 instanced, textured, lambert-lit cubes (one instanced draw call) plus
// 64 textured quads with per-draw dynamic constant buffers (Map/WRITE_DISCARD each
// draw) into an offscreen RGBA8 render target with a D32_FLOAT depth buffer, then a
// fullscreen post pass (vignette) to the backbuffer. Pumps PeekMessageA each frame,
// reads back the centre/corner pixels and prints fps plus CPU record/draw times.
#include "d3d11_bench_shaders.h"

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
typedef long (*FnCreateDSV)(void *, void *, const void *, void **);
typedef long (*FnCreateSRV)(void *, void *, const void *, void **);
typedef long (*FnCreateTex2D)(void *, const void *, const void *, void **);
typedef long (*FnCreateVS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreatePS)(void *, const void *, unsigned long long, void *, void **);
typedef long (*FnCreateLayout)(void *, const void *, unsigned, const void *, unsigned long long, void **);
typedef long (*FnCreateBuf)(void *, const void *, const void *, void **);
typedef long (*FnCreateSampler)(void *, const void *, void **);
typedef long (*FnCreateRaster)(void *, const void *, void **);
typedef long (*FnCreateDSS)(void *, const void *, void **);
typedef void (*FnClearRTV)(void *, void *, const float *);
typedef void (*FnClearDSV)(void *, void *, unsigned, float, unsigned char);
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
typedef void (*FnPSSetCB)(void *, unsigned, unsigned, void **);
typedef void (*FnPSSetSRV)(void *, unsigned, unsigned, void **);
typedef void (*FnPSSetSamplers)(void *, unsigned, unsigned, void **);
typedef void (*FnDrawIndexed)(void *, unsigned, unsigned, int);
typedef void (*FnDrawIndexedInstanced)(void *, unsigned, unsigned, unsigned, int, unsigned);
typedef void (*FnDraw)(void *, unsigned, unsigned);
typedef void (*FnOMSetRT)(void *, unsigned, void **, void *);
typedef void (*FnOMSetDSS)(void *, void *, unsigned);
typedef void (*FnRSSetState)(void *, void *);
typedef void (*FnRSSetViewports)(void *, unsigned, const void *);
typedef void (*FnRSSetScissorRects)(void *, unsigned, const void *);

static void *vfn(void *obj, unsigned idx) { return ((void ***)obj)[0][idx]; }

static const Guid IID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}
};

int _fltused = 1;

typedef struct { float x, y, z; float nx, ny, nz; float u, v; } CubeVertex;
typedef struct { float x, y, z; float u, v; } QuadVertex;
typedef struct { float x, y, z, scale; float r, g, b, a; } Instance;

static void mat_mul(float *c, const float *a, const float *b) {
    for (int r = 0; r < 4; r++)
        for (int k = 0; k < 4; k++) {
            float s = 0.0f;
            for (int j = 0; j < 4; j++) s += a[r * 4 + j] * b[j * 4 + k];
            c[r * 4 + k] = s;
        }
}

static void mat_identity(float *m) {
    for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

static void mat_translate(float *m, float x, float y, float z) {
    mat_identity(m);
    m[12] = x; m[13] = y; m[14] = z;
}

static float bench_sin(float x) {
    const float pi = 3.14159265358979f;
    const float two_pi = 6.28318530717959f;
    while (x > pi) x -= two_pi;
    while (x < -pi) x += two_pi;
    if (x > pi * 0.5f) x = pi - x;
    if (x < -pi * 0.5f) x = -pi - x;
    float x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6.0f + x2 * (1.0f / 120.0f + x2 * (-1.0f / 5040.0f + x2 * (1.0f / 362880.0f + x2 * (-1.0f / 39916800.0f))))));
}

static float bench_cos(float x) {
    const float pi = 3.14159265358979f;
    const float two_pi = 6.28318530717959f;
    float sign = 1.0f;
    while (x > pi) x -= two_pi;
    while (x < -pi) x += two_pi;
    if (x > pi * 0.5f) { x = pi - x; sign = -1.0f; }
    if (x < -pi * 0.5f) { x = -pi - x; sign = -1.0f; }
    float x2 = x * x;
    return sign * (1.0f + x2 * (-0.5f + x2 * (1.0f / 24.0f + x2 * (-1.0f / 720.0f + x2 * (1.0f / 40320.0f + x2 * (-1.0f / 3628800.0f + x2 * (1.0f / 479001600.0f)))))));
}

static float bench_tan(float x) { return bench_sin(x) / bench_cos(x); }

static void mat_rot_y(float *m, float a) {
    float c = bench_cos(a), s = bench_sin(a);
    mat_identity(m);
    m[0] = c; m[2] = s;
    m[8] = -s; m[10] = c;
}

static void mat_rot_x(float *m, float a) {
    float c = bench_cos(a), s = bench_sin(a);
    mat_identity(m);
    m[5] = c; m[6] = -s;
    m[9] = s; m[10] = c;
}

static void mat_rot_z(float *m, float a) {
    float c = bench_cos(a), s = bench_sin(a);
    mat_identity(m);
    m[0] = c; m[1] = s;
    m[4] = -s; m[5] = c;
}

static void mat_perspective(float *m, float fovy, float aspect, float zn, float zf) {
    float f = 1.0f / bench_tan(fovy * 0.5f);
    for (int i = 0; i < 16; i++) m[i] = 0.0f;
    m[0] = f / aspect;
    m[5] = f;
    m[10] = zf / (zf - zn);
    m[11] = 1.0f;
    m[14] = -zn * zf / (zf - zn);
}

static void set_face(CubeVertex *v, int base, float nx, float ny, float nz,
                     float x0, float y0, float z0, float x1, float y1, float z1,
                     float x2, float y2, float z2, float x3, float y3, float z3) {
    float px[4] = { x0, x1, x2, x3 };
    float py[4] = { y0, y1, y2, y3 };
    float pz[4] = { z0, z1, z2, z3 };
    float u[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    float vv[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
    for (int i = 0; i < 4; i++) {
        CubeVertex *t = &v[base + i];
        t->x = px[i]; t->y = py[i]; t->z = pz[i];
        t->nx = nx; t->ny = ny; t->nz = nz;
        t->u = u[i]; t->v = vv[i];
    }
}

void mainCRTStartup(void) {
    void *hwnd = CreateWindowExA(0, "lysis", "d3d11bench", 0x00CF0000u, 20, 20, 960, 540, 0, 0, 0, 0);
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
    printf("D3D11CreateDeviceAndSwapChain rc=%x swap=%p dev=%p ctx=%p fl=%x\n", (unsigned)rc, swap, dev, ctx, fl);
    if (rc != 0 || !swap || !dev || !ctx) ExitProcess(1);

    void *back = 0;
    long gr = ((FnGetBuffer)vfn(swap, 9))(swap, 0, &IID_ID3D11Texture2D, &back);
    if (gr != 0 || !back) { printf("GetBuffer rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *back_rtv = 0;
    gr = ((FnCreateRTV)vfn(dev, 9))(dev, back, 0, &back_rtv);
    if (gr != 0 || !back_rtv) { printf("CreateBackRTV rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Offscreen scene target: 960x540 RGBA8, render target + shader resource.
    Tex2DDesc od;
    unsigned char *oz = (unsigned char *)&od;
    for (unsigned long i = 0; i < sizeof(od); i++) oz[i] = 0;
    od.Width = 960; od.Height = 540; od.MipLevels = 1; od.ArraySize = 1; od.Format = 28;
    od.SampleCount = 1; od.Usage = 0; od.BindFlags = 0x28;
    void *scene_tex = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &od, 0, &scene_tex);
    if (gr != 0 || !scene_tex) { printf("CreateSceneTexture rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *scene_rtv = 0, *scene_srv = 0;
    gr = ((FnCreateRTV)vfn(dev, 9))(dev, scene_tex, 0, &scene_rtv);
    if (gr != 0 || !scene_rtv) { printf("CreateSceneRTV rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreateSRV)vfn(dev, 7))(dev, scene_tex, 0, &scene_srv);
    if (gr != 0 || !scene_srv) { printf("CreateSceneSRV rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Depth buffer: 960x540 D32_FLOAT.
    Tex2DDesc dd;
    unsigned char *dz = (unsigned char *)&dd;
    for (unsigned long i = 0; i < sizeof(dd); i++) dz[i] = 0;
    dd.Width = 960; dd.Height = 540; dd.MipLevels = 1; dd.ArraySize = 1; dd.Format = 40;
    dd.SampleCount = 1; dd.Usage = 0; dd.BindFlags = 0x40;
    void *depth = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &dd, 0, &depth);
    if (gr != 0 || !depth) { printf("CreateDepthTexture rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *dsv = 0;
    gr = ((FnCreateDSV)vfn(dev, 10))(dev, depth, 0, &dsv);
    if (gr != 0 || !dsv) { printf("CreateDepthStencilView rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Staging texture for backbuffer readback.
    Tex2DDesc td;
    unsigned char *tz = (unsigned char *)&td;
    for (unsigned long i = 0; i < sizeof(td); i++) tz[i] = 0;
    td.Width = 960; td.Height = 540; td.MipLevels = 1; td.ArraySize = 1; td.Format = 28;
    td.SampleCount = 1; td.Usage = 3; td.CPUAccessFlags = 0x20000;
    void *staging = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &td, 0, &staging);
    if (gr != 0 || !staging) { printf("CreateTexture2D rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // 64x64 RGBA8 checkerboard texture.
    static unsigned char texels[64 * 64 * 4];
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            int cell = ((x >> 3) + (y >> 3)) & 1;
            unsigned char r = cell ? 64 : 255;
            unsigned char g = 64;
            unsigned char b = cell ? 255 : 64;
            if (x >= 30 && x <= 33 && y >= 30 && y <= 33) { r = 255; g = 255; b = 255; }
            unsigned char *p = &texels[(y * 64 + x) * 4];
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
        }
    }
    Tex2DDesc txd;
    unsigned char *txz = (unsigned char *)&txd;
    for (unsigned long i = 0; i < sizeof(txd); i++) txz[i] = 0;
    txd.Width = 64; txd.Height = 64; txd.MipLevels = 1; txd.ArraySize = 1; txd.Format = 28;
    txd.SampleCount = 1; txd.Usage = 0; txd.BindFlags = 8;
    SubresourceData stx;
    stx.pSysMem = texels; stx.SysMemPitch = 64 * 4; stx.SysMemSlicePitch = 0;
    void *tex = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &txd, &stx, &tex);
    if (gr != 0 || !tex) { printf("CreateTexture2D(tex) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *srv = 0;
    gr = ((FnCreateSRV)vfn(dev, 7))(dev, tex, 0, &srv);
    if (gr != 0 || !srv) { printf("CreateShaderResourceView rc=%x\n", (unsigned)gr); ExitProcess(1); }

    SamplerDesc smd;
    unsigned char *smz = (unsigned char *)&smd;
    for (unsigned long i = 0; i < sizeof(smd); i++) smz[i] = 0;
    smd.Filter = 0x15;
    smd.AddressU = 1; smd.AddressV = 1; smd.AddressW = 1;
    smd.MaxAnisotropy = 1;
    smd.ComparisonFunc = 1;
    smd.MinLOD = 0.0f;
    smd.MaxLOD = 3.402823466e+38f;
    void *sampler = 0;
    gr = ((FnCreateSampler)vfn(dev, 23))(dev, &smd, &sampler);
    if (gr != 0 || !sampler) { printf("CreateSamplerState rc=%x\n", (unsigned)gr); ExitProcess(1); }

    RasterizerDesc rsd;
    unsigned char *rsz = (unsigned char *)&rsd;
    for (unsigned long i = 0; i < sizeof(rsd); i++) rsz[i] = 0;
    rsd.FillMode = 3;
    rsd.CullMode = 1;
    rsd.DepthClipEnable = 1;
    void *rs = 0;
    gr = ((FnCreateRaster)vfn(dev, 22))(dev, &rsd, &rs);
    if (gr != 0 || !rs) { printf("CreateRasterizerState rc=%x\n", (unsigned)gr); ExitProcess(1); }

    DepthStencilDesc dsd;
    unsigned char *dsz = (unsigned char *)&dsd;
    for (unsigned long i = 0; i < sizeof(dsd); i++) dsz[i] = 0;
    dsd.DepthEnable = 1;
    dsd.DepthWriteMask = 1;
    dsd.DepthFunc = 2;
    dsd.StencilReadMask = 0xff;
    dsd.StencilWriteMask = 0xff;
    void *dss = 0;
    gr = ((FnCreateDSS)vfn(dev, 21))(dev, &dsd, &dss);
    if (gr != 0 || !dss) { printf("CreateDepthStencilState rc=%x\n", (unsigned)gr); ExitProcess(1); }

    void *vs_scene = 0, *ps_scene = 0, *vs_quad = 0, *ps_quad = 0, *vs_post = 0, *ps_post = 0;
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_Bench_VS_Scene, sizeof(D3D11_Bench_VS_Scene), 0, &vs_scene);
    if (gr != 0 || !vs_scene) { printf("CreateVS(scene) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_Bench_PS_Scene, sizeof(D3D11_Bench_PS_Scene), 0, &ps_scene);
    if (gr != 0 || !ps_scene) { printf("CreatePS(scene) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_Bench_VS_Quad, sizeof(D3D11_Bench_VS_Quad), 0, &vs_quad);
    if (gr != 0 || !vs_quad) { printf("CreateVS(quad) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_Bench_PS_Quad, sizeof(D3D11_Bench_PS_Quad), 0, &ps_quad);
    if (gr != 0 || !ps_quad) { printf("CreatePS(quad) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_Bench_VS_Post, sizeof(D3D11_Bench_VS_Post), 0, &vs_post);
    if (gr != 0 || !vs_post) { printf("CreateVS(post) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_Bench_PS_Post, sizeof(D3D11_Bench_PS_Post), 0, &ps_post);
    if (gr != 0 || !ps_post) { printf("CreatePS(post) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    InputElementDesc el[5];
    el[0].SemanticName = "POSITION"; el[0].SemanticIndex = 0; el[0].Format = 6; el[0].InputSlot = 0; el[0].AlignedByteOffset = 0; el[0].InputSlotClass = 0; el[0].InstanceDataStepRate = 0;
    el[1].SemanticName = "NORMAL"; el[1].SemanticIndex = 0; el[1].Format = 6; el[1].InputSlot = 0; el[1].AlignedByteOffset = 12; el[1].InputSlotClass = 0; el[1].InstanceDataStepRate = 0;
    el[2].SemanticName = "TEXCOORD"; el[2].SemanticIndex = 0; el[2].Format = 16; el[2].InputSlot = 0; el[2].AlignedByteOffset = 24; el[2].InputSlotClass = 0; el[2].InstanceDataStepRate = 0;
    el[3].SemanticName = "INSTANCE"; el[3].SemanticIndex = 0; el[3].Format = 2; el[3].InputSlot = 1; el[3].AlignedByteOffset = 0; el[3].InputSlotClass = 1; el[3].InstanceDataStepRate = 1;
    el[4].SemanticName = "INSTANCE"; el[4].SemanticIndex = 1; el[4].Format = 2; el[4].InputSlot = 1; el[4].AlignedByteOffset = 16; el[4].InputSlotClass = 1; el[4].InstanceDataStepRate = 1;
    void *scene_layout = 0;
    gr = ((FnCreateLayout)vfn(dev, 11))(dev, el, 5, D3D11_Bench_VS_Scene, sizeof(D3D11_Bench_VS_Scene), &scene_layout);
    if (gr != 0 || !scene_layout) { printf("CreateInputLayout(scene) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    InputElementDesc ql[2];
    ql[0].SemanticName = "POSITION"; ql[0].SemanticIndex = 0; ql[0].Format = 6; ql[0].InputSlot = 0; ql[0].AlignedByteOffset = 0; ql[0].InputSlotClass = 0; ql[0].InstanceDataStepRate = 0;
    ql[1].SemanticName = "TEXCOORD"; ql[1].SemanticIndex = 0; ql[1].Format = 16; ql[1].InputSlot = 0; ql[1].AlignedByteOffset = 12; ql[1].InputSlotClass = 0; ql[1].InstanceDataStepRate = 0;
    void *quad_layout = 0;
    gr = ((FnCreateLayout)vfn(dev, 11))(dev, ql, 2, D3D11_Bench_VS_Quad, sizeof(D3D11_Bench_VS_Quad), &quad_layout);
    if (gr != 0 || !quad_layout) { printf("CreateInputLayout(quad) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    void *post_layout = 0;
    gr = ((FnCreateLayout)vfn(dev, 11))(dev, ql, 2, D3D11_Bench_VS_Post, sizeof(D3D11_Bench_VS_Post), &post_layout);
    if (gr != 0 || !post_layout) { printf("CreateInputLayout(post) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Cube: 6 faces x 4 vertices, 36 uint16 indices.
    CubeVertex cube[24];
    set_face(cube, 0,  0, 0, -1,  -0.5f, -0.5f, -0.5f,  -0.5f,  0.5f, -0.5f,   0.5f,  0.5f, -0.5f,   0.5f, -0.5f, -0.5f);
    set_face(cube, 4,  0, 0,  1,   0.5f, -0.5f,  0.5f,   0.5f,  0.5f,  0.5f,  -0.5f,  0.5f,  0.5f,  -0.5f, -0.5f,  0.5f);
    set_face(cube, 8, -1, 0,  0,  -0.5f, -0.5f,  0.5f,  -0.5f,  0.5f,  0.5f,  -0.5f,  0.5f, -0.5f,  -0.5f, -0.5f, -0.5f);
    set_face(cube, 12, 1, 0,  0,   0.5f, -0.5f, -0.5f,   0.5f,  0.5f, -0.5f,   0.5f,  0.5f,  0.5f,   0.5f, -0.5f,  0.5f);
    set_face(cube, 16, 0, 1,  0,  -0.5f,  0.5f, -0.5f,  -0.5f,  0.5f,  0.5f,   0.5f,  0.5f,  0.5f,   0.5f,  0.5f, -0.5f);
    set_face(cube, 20, 0, -1, 0,  -0.5f, -0.5f,  0.5f,  -0.5f, -0.5f, -0.5f,   0.5f, -0.5f, -0.5f,   0.5f, -0.5f,  0.5f);
    unsigned short cube_idx[36];
    for (int f = 0; f < 6; f++) {
        int b = f * 4;
        cube_idx[f * 6 + 0] = (unsigned short)(b + 0);
        cube_idx[f * 6 + 1] = (unsigned short)(b + 1);
        cube_idx[f * 6 + 2] = (unsigned short)(b + 2);
        cube_idx[f * 6 + 3] = (unsigned short)(b + 0);
        cube_idx[f * 6 + 4] = (unsigned short)(b + 2);
        cube_idx[f * 6 + 5] = (unsigned short)(b + 3);
    }
    BufferDesc bd;
    unsigned char *bz = (unsigned char *)&bd;
    for (unsigned long i = 0; i < sizeof(bd); i++) bz[i] = 0;
    bd.ByteWidth = sizeof(cube);
    bd.Usage = 0;
    bd.BindFlags = 1;
    SubresourceData sv;
    sv.pSysMem = cube; sv.SysMemPitch = 0; sv.SysMemSlicePitch = 0;
    void *cube_vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &bd, &sv, &cube_vb);
    if (gr != 0 || !cube_vb) { printf("CreateVertexBuffer(cube) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    BufferDesc ibd;
    unsigned char *ibz = (unsigned char *)&ibd;
    for (unsigned long i = 0; i < sizeof(ibd); i++) ibz[i] = 0;
    ibd.ByteWidth = sizeof(cube_idx);
    ibd.Usage = 0;
    ibd.BindFlags = 2;
    SubresourceData sib;
    sib.pSysMem = cube_idx; sib.SysMemPitch = 0; sib.SysMemSlicePitch = 0;
    void *cube_ib = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &ibd, &sib, &cube_ib);
    if (gr != 0 || !cube_ib) { printf("CreateIndexBuffer(cube) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // 512 instances in an 8x8x8 grid.
    static Instance inst[512];
    for (int i = 0; i < 512; i++) {
        inst[i].x = ((float)(i & 7) - 3.5f) * 1.2f;
        inst[i].y = ((float)((i >> 3) & 7) - 3.5f) * 1.2f;
        inst[i].z = (float)((i >> 6) & 7) * 1.2f + 1.0f;
        inst[i].scale = 0.4f;
        inst[i].r = 0.5f + 0.5f * bench_sin((float)i * 0.7f);
        inst[i].g = 0.5f + 0.5f * bench_sin((float)i * 1.3f + 1.0f);
        inst[i].b = 0.5f + 0.5f * bench_sin((float)i * 2.1f + 2.0f);
        inst[i].a = 1.0f;
    }
    BufferDesc instd;
    unsigned char *inz = (unsigned char *)&instd;
    for (unsigned long i = 0; i < sizeof(instd); i++) inz[i] = 0;
    instd.ByteWidth = sizeof(inst);
    instd.Usage = 0;
    instd.BindFlags = 1;
    SubresourceData sinst;
    sinst.pSysMem = inst; sinst.SysMemPitch = 0; sinst.SysMemSlicePitch = 0;
    void *inst_vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &instd, &sinst, &inst_vb);
    if (gr != 0 || !inst_vb) { printf("CreateVertexBuffer(inst) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Quad: 4 vertices, 6 indices.
    QuadVertex quad[4];
    quad[0].x = -0.5f; quad[0].y = -0.5f; quad[0].z = 0.0f; quad[0].u = 0.0f; quad[0].v = 1.0f;
    quad[1].x =  0.5f; quad[1].y = -0.5f; quad[1].z = 0.0f; quad[1].u = 1.0f; quad[1].v = 1.0f;
    quad[2].x =  0.5f; quad[2].y =  0.5f; quad[2].z = 0.0f; quad[2].u = 1.0f; quad[2].v = 0.0f;
    quad[3].x = -0.5f; quad[3].y =  0.5f; quad[3].z = 0.0f; quad[3].u = 0.0f; quad[3].v = 0.0f;
    unsigned short quad_idx[6] = { 0, 1, 2, 0, 2, 3 };
    BufferDesc qbd;
    unsigned char *qbz = (unsigned char *)&qbd;
    for (unsigned long i = 0; i < sizeof(qbd); i++) qbz[i] = 0;
    qbd.ByteWidth = sizeof(quad);
    qbd.Usage = 0;
    qbd.BindFlags = 1;
    SubresourceData sqv;
    sqv.pSysMem = quad; sqv.SysMemPitch = 0; sqv.SysMemSlicePitch = 0;
    void *quad_vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &qbd, &sqv, &quad_vb);
    if (gr != 0 || !quad_vb) { printf("CreateVertexBuffer(quad) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    BufferDesc qibd;
    unsigned char *qibz = (unsigned char *)&qibd;
    for (unsigned long i = 0; i < sizeof(qibd); i++) qibz[i] = 0;
    qibd.ByteWidth = sizeof(quad_idx);
    qibd.Usage = 0;
    qibd.BindFlags = 2;
    SubresourceData sqib;
    sqib.pSysMem = quad_idx; sqib.SysMemPitch = 0; sqib.SysMemSlicePitch = 0;
    void *quad_ib = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &qibd, &sqib, &quad_ib);
    if (gr != 0 || !quad_ib) { printf("CreateIndexBuffer(quad) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Fullscreen triangle for the post pass.
    QuadVertex tri[3];
    tri[0].x = -1.0f; tri[0].y = -1.0f; tri[0].z = 0.0f; tri[0].u = 0.0f; tri[0].v = 1.0f;
    tri[1].x =  3.0f; tri[1].y = -1.0f; tri[1].z = 0.0f; tri[1].u = 2.0f; tri[1].v = 1.0f;
    tri[2].x = -1.0f; tri[2].y =  3.0f; tri[2].z = 0.0f; tri[2].u = 0.0f; tri[2].v = -1.0f;
    BufferDesc tbd;
    unsigned char *tbz = (unsigned char *)&tbd;
    for (unsigned long i = 0; i < sizeof(tbd); i++) tbz[i] = 0;
    tbd.ByteWidth = sizeof(tri);
    tbd.Usage = 0;
    tbd.BindFlags = 1;
    SubresourceData stv;
    stv.pSysMem = tri; stv.SysMemPitch = 0; stv.SysMemSlicePitch = 0;
    void *tri_vb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &tbd, &stv, &tri_vb);
    if (gr != 0 || !tri_vb) { printf("CreateVertexBuffer(tri) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // Dynamic constant buffers: Frame (96 bytes: viewProj + lightDir + params) and Draw (80 bytes: model + tint).
    BufferDesc fbd;
    unsigned char *fbz = (unsigned char *)&fbd;
    for (unsigned long i = 0; i < sizeof(fbd); i++) fbz[i] = 0;
    fbd.ByteWidth = 96;
    fbd.Usage = 2;
    fbd.BindFlags = 4;
    fbd.CPUAccessFlags = 0x10000;
    void *frame_cb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &fbd, 0, &frame_cb);
    if (gr != 0 || !frame_cb) { printf("CreateConstantBuffer(frame) rc=%x\n", (unsigned)gr); ExitProcess(1); }
    BufferDesc dbd;
    unsigned char *dbz = (unsigned char *)&dbd;
    for (unsigned long i = 0; i < sizeof(dbd); i++) dbz[i] = 0;
    dbd.ByteWidth = 80;
    dbd.Usage = 2;
    dbd.BindFlags = 4;
    dbd.CPUAccessFlags = 0x10000;
    void *draw_cb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &dbd, 0, &draw_cb);
    if (gr != 0 || !draw_cb) { printf("CreateConstantBuffer(draw) rc=%x\n", (unsigned)gr); ExitProcess(1); }

    float proj[16], view[16];
    mat_perspective(proj, 1.04719755f, 960.0f / 540.0f, 0.5f, 50.0f);
    mat_translate(view, 0.0f, 0.0f, 8.0f);

    unsigned int cube_stride = sizeof(CubeVertex), inst_stride = sizeof(Instance), quad_stride = sizeof(QuadVertex);
    unsigned int zero = 0;
    float viewport[6] = { 0.0f, 0.0f, 960.0f, 540.0f, 0.0f, 1.0f };
    int scissor[4] = { 0, 0, 960, 540 };
    ((FnRSSetViewports)vfn(ctx, 44))(ctx, 1, viewport);
    ((FnRSSetScissorRects)vfn(ctx, 45))(ctx, 1, scissor);
    float bg[4] = { 0.1f, 0.15f, 0.2f, 1.0f };
    const int frames = 120;
    unsigned last_center = 0, last_corner = 0;
    long long freq = 0, t0 = 0, t1 = 0, tdraw = 0, trec = 0;
    QueryPerformanceFrequency(&freq);
    for (int f = 0; f < 130; f++) {
        long long td0 = 0, td1 = 0;
        QueryPerformanceCounter(&td0);
        float angle = (float)f * 0.03f;
        float ry[16], rx[16], tr[16], m[16], model[16], viewProj[16];
        mat_rot_y(ry, angle);
        mat_rot_x(rx, angle * 0.7f);
        mat_mul(m, ry, rx);
        mat_translate(tr, 0.0f, 0.0f, 0.0f);
        mat_mul(model, m, tr);
        mat_mul(viewProj, view, proj);

        unsigned char mp[24];
        for (int i = 0; i < 24; i++) mp[i] = 0;
        if (((FnMap)vfn(ctx, 14))(ctx, frame_cb, 0, 4, 0, mp) == 0) {
            float *dst = *(float **)mp;
            for (int i = 0; i < 16; i++) dst[i] = viewProj[i];
            dst[16] = 0.3f; dst[17] = 0.5f; dst[18] = -0.8f; dst[19] = angle;
            dst[20] = 1.5f; dst[21] = 0.0f; dst[22] = 0.0f; dst[23] = 0.0f;
            ((FnUnmap)vfn(ctx, 15))(ctx, frame_cb, 0);
        }

        // Scene pass: offscreen target + depth.
        ((FnClearRTV)vfn(ctx, 50))(ctx, scene_rtv, bg);
        ((FnClearDSV)vfn(ctx, 53))(ctx, dsv, 1, 1.0f, 0);
        ((FnOMSetRT)vfn(ctx, 33))(ctx, 1, &scene_rtv, dsv);
        ((FnRSSetState)vfn(ctx, 43))(ctx, rs);
        ((FnOMSetDSS)vfn(ctx, 36))(ctx, dss, 0);
        ((FnSetInputLayout)vfn(ctx, 17))(ctx, scene_layout);
        ((FnSetTopology)vfn(ctx, 24))(ctx, 4);
        ((FnVSSetShader)vfn(ctx, 11))(ctx, vs_scene, 0, 0);
        ((FnPSSetShader)vfn(ctx, 9))(ctx, ps_scene, 0, 0);
        ((FnPSSetSRV)vfn(ctx, 8))(ctx, 0, 1, &srv);
        ((FnPSSetSamplers)vfn(ctx, 10))(ctx, 0, 1, &sampler);
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &frame_cb);
        void *scene_vbs[2] = { cube_vb, inst_vb };
        unsigned int scene_strides[2] = { cube_stride, inst_stride };
        unsigned int scene_offsets[2] = { 0, 0 };
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 2, scene_vbs, scene_strides, scene_offsets);
        ((FnIASetIB)vfn(ctx, 19))(ctx, cube_ib, 57, 0);
        ((FnDrawIndexedInstanced)vfn(ctx, 20))(ctx, 36, 512, 0, 0, 0);

        // 64 textured quads, each with its own dynamic constant buffer update.
        ((FnSetInputLayout)vfn(ctx, 17))(ctx, quad_layout);
        ((FnVSSetShader)vfn(ctx, 11))(ctx, vs_quad, 0, 0);
        ((FnPSSetShader)vfn(ctx, 9))(ctx, ps_quad, 0, 0);
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 1, &quad_vb, &quad_stride, &zero);
        ((FnIASetIB)vfn(ctx, 19))(ctx, quad_ib, 57, 0);
        for (int q = 0; q < 64; q++) {
            float qr[16], qm[16], qtr[16], qmodel[16];
            mat_rot_z(qr, angle * 1.7f + (float)q * 0.4f);
            mat_translate(qtr, ((float)(q & 7) - 3.5f) * 0.7f, ((float)(q >> 3) - 3.5f) * 0.7f, -2.0f - (float)(q % 3) * 0.15f);
            mat_mul(qm, qr, qtr);
            mat_mul(qmodel, qm, viewProj);
            for (int i = 0; i < 24; i++) mp[i] = 0;
            if (((FnMap)vfn(ctx, 14))(ctx, draw_cb, 0, 4, 0, mp) == 0) {
                float *dst = *(float **)mp;
                for (int i = 0; i < 16; i++) dst[i] = qmodel[i];
                dst[16] = 0.8f; dst[17] = 0.9f; dst[18] = 1.0f; dst[19] = 1.0f;
                ((FnUnmap)vfn(ctx, 15))(ctx, draw_cb, 0);
            }
            void *cbs[2] = { frame_cb, draw_cb };
            ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 2, cbs);
            ((FnDrawIndexed)vfn(ctx, 12))(ctx, 6, 0, 0);
        }
        long long tr1 = 0;
        QueryPerformanceCounter(&tr1);
        if (f >= 10) trec += tr1 - td0;

        // Post pass: fullscreen triangle sampling the offscreen scene target to the backbuffer.
        ((FnOMSetRT)vfn(ctx, 33))(ctx, 1, &back_rtv, 0);
        ((FnSetInputLayout)vfn(ctx, 17))(ctx, post_layout);
        ((FnVSSetShader)vfn(ctx, 11))(ctx, vs_post, 0, 0);
        ((FnPSSetShader)vfn(ctx, 9))(ctx, ps_post, 0, 0);
        ((FnPSSetSRV)vfn(ctx, 8))(ctx, 0, 1, &scene_srv);
        ((FnPSSetSamplers)vfn(ctx, 10))(ctx, 0, 1, &sampler);
        ((FnPSSetCB)vfn(ctx, 16))(ctx, 0, 1, &frame_cb);
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 1, &tri_vb, &quad_stride, &zero);
        ((FnDraw)vfn(ctx, 13))(ctx, 3, 0);

        ((FnCopyRes)vfn(ctx, 47))(ctx, staging, back);
        unsigned char mpr[24];
        for (int i = 0; i < 24; i++) mpr[i] = 0;
        long mr = 1;
        for (int tries = 0; tries < 100 && mr != 0; tries++)
            mr = ((FnMap)vfn(ctx, 14))(ctx, staging, 0, 1, 0, mpr);
        if (mr == 0) {
            unsigned char *base = *(unsigned char **)mpr;
            unsigned int pitch = *(unsigned int *)(mpr + 8);
            unsigned char *c = base + 270 * pitch + 480 * 4;
            unsigned char *k = base + 10 * pitch + 10 * 4;
            last_center = ((unsigned)c[0] << 24) | ((unsigned)c[1] << 16) | ((unsigned)c[2] << 8) | c[3];
            last_corner = ((unsigned)k[0] << 24) | ((unsigned)k[1] << 16) | ((unsigned)k[2] << 8) | k[3];
            ((FnUnmap)vfn(ctx, 15))(ctx, staging, 0);
        }
        QueryPerformanceCounter(&td1);
        if (f >= 10) tdraw += td1 - td0;
        unsigned char msg[48];
        for (int i = 0; i < 48; i++) msg[i] = 0;
        while (PeekMessageA(msg, 0, 0, 0, 1)) {
            if (*(unsigned int *)(msg + 8) == 0x12) ExitProcess(0);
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
    double draw_us = (double)tdraw * 1000000.0 / (double)freq / (double)frames;
    printf("DRAW_US %d\n", (int)draw_us);
    double rec_us = (double)trec * 1000000.0 / (double)freq / (double)frames;
    printf("RECORD_US %d\n", (int)rec_us);
    ExitProcess(0);
}
