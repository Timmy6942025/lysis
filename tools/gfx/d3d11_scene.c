// d3d11_scene.c — richer D3D11 sample for the lysis DXVK routing path.
// Draws two textured, depth-tested, spinning cubes with a dynamic constant buffer
// (Map/WRITE_DISCARD each draw), a 64x64 procedural texture + linear sampler, a
// D32_FLOAT depth buffer, a rasterizer state and a depth-stencil state, plus a
// static green cube drawn last behind the first cube to prove the depth test
// rejects farther fragments. Pumps PeekMessageA each frame, reads back the
// centre/corner pixels and prints fps plus the CPU record time per frame.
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

int _fltused = 1;

typedef struct { float x, y, z; float u, v; float r, g, b, a; } TriVertex;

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

// The sample links only printf/exit from ucrtbase, so it carries its own
// sin/cos/tan (Taylor series on [-pi/2, pi/2] after range reduction).
static float scene_sin(float x) {
    const float pi = 3.14159265358979f;
    const float two_pi = 6.28318530717959f;
    while (x > pi) x -= two_pi;
    while (x < -pi) x += two_pi;
    if (x > pi * 0.5f) x = pi - x;
    if (x < -pi * 0.5f) x = -pi - x;
    float x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6.0f + x2 * (1.0f / 120.0f + x2 * (-1.0f / 5040.0f + x2 * (1.0f / 362880.0f + x2 * (-1.0f / 39916800.0f))))));
}

static float scene_cos(float x) {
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

static float scene_tan(float x) { return scene_sin(x) / scene_cos(x); }

static void mat_rot_y(float *m, float a) {
    float c = scene_cos(a), s = scene_sin(a);
    mat_identity(m);
    m[0] = c; m[2] = s;
    m[8] = -s; m[10] = c;
}

static void mat_rot_x(float *m, float a) {
    float c = scene_cos(a), s = scene_sin(a);
    mat_identity(m);
    m[5] = c; m[6] = -s;
    m[9] = s; m[10] = c;
}

static void mat_perspective(float *m, float fovy, float aspect, float zn, float zf) {
    float f = 1.0f / scene_tan(fovy * 0.5f);
    for (int i = 0; i < 16; i++) m[i] = 0.0f;
    m[0] = f / aspect;
    m[5] = f;
    m[10] = zf / (zf - zn);
    m[11] = 1.0f;
    m[14] = -zn * zf / (zf - zn);
}

static void set_face(TriVertex *v, int base, float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, float x3, float y3, float z3) {
    float px[4] = { x0, x1, x2, x3 };
    float py[4] = { y0, y1, y2, y3 };
    float pz[4] = { z0, z1, z2, z3 };
    float u[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    float vv[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
    for (int i = 0; i < 4; i++) {
        TriVertex *t = &v[base + i];
        t->x = px[i]; t->y = py[i]; t->z = pz[i];
        t->u = u[i]; t->v = vv[i];
        t->r = 1.0f; t->g = 1.0f; t->b = 1.0f; t->a = 1.0f;
    }
}

void mainCRTStartup(void) {
    void *hwnd = CreateWindowExA(0, "lysis", "d3d11scene", 0x00CF0000u, 20, 20, 960, 540, 0, 0, 0, 0);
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

    // Depth buffer: 960x540 D32_FLOAT, bound as a depth-stencil view.
    Tex2DDesc dd;
    unsigned char *dz = (unsigned char *)&dd;
    for (unsigned long i = 0; i < sizeof(dd); i++) dz[i] = 0;
    dd.Width = 960; dd.Height = 540; dd.MipLevels = 1; dd.ArraySize = 1; dd.Format = 40;
    dd.SampleCount = 1; dd.Usage = 0; dd.BindFlags = 0x40;
    void *depth = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &dd, 0, &depth);
    printf("CreateDepthTexture rc=%x depth=%p\n", (unsigned)gr, depth);
    if (gr != 0 || !depth) ExitProcess(1);
    void *dsv = 0;
    gr = ((FnCreateDSV)vfn(dev, 10))(dev, depth, 0, &dsv);
    printf("CreateDepthStencilView rc=%x dsv=%p\n", (unsigned)gr, dsv);
    if (gr != 0 || !dsv) ExitProcess(1);

    // Staging texture for readback.
    Tex2DDesc td;
    unsigned char *tz = (unsigned char *)&td;
    for (unsigned long i = 0; i < sizeof(td); i++) tz[i] = 0;
    td.Width = 960; td.Height = 540; td.MipLevels = 1; td.ArraySize = 1; td.Format = 28;
    td.SampleCount = 1; td.Usage = 3; td.CPUAccessFlags = 0x20000;
    void *staging = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &td, 0, &staging);
    if (gr != 0 || !staging) { printf("CreateTexture2D rc=%x\n", (unsigned)gr); ExitProcess(1); }

    // 64x64 RGBA8 checkerboard with a white centre block.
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
    printf("CreateTexture2D(tex) rc=%x tex=%p\n", (unsigned)gr, tex);
    if (gr != 0 || !tex) ExitProcess(1);
    void *srv = 0;
    gr = ((FnCreateSRV)vfn(dev, 7))(dev, tex, 0, &srv);
    printf("CreateShaderResourceView rc=%x srv=%p\n", (unsigned)gr, srv);
    if (gr != 0 || !srv) ExitProcess(1);

    SamplerDesc smd;
    unsigned char *smz = (unsigned char *)&smd;
    for (unsigned long i = 0; i < sizeof(smd); i++) smz[i] = 0;
    smd.Filter = 0x15; // MIN_MAG_MIP_LINEAR
    smd.AddressU = 1; smd.AddressV = 1; smd.AddressW = 1; // WRAP
    smd.MaxAnisotropy = 1;
    smd.ComparisonFunc = 1; // NEVER
    smd.MinLOD = 0.0f;
    smd.MaxLOD = 3.402823466e+38f;
    void *sampler = 0;
    gr = ((FnCreateSampler)vfn(dev, 23))(dev, &smd, &sampler);
    printf("CreateSamplerState rc=%x sampler=%p\n", (unsigned)gr, sampler);
    if (gr != 0 || !sampler) ExitProcess(1);

    RasterizerDesc rsd;
    unsigned char *rsz = (unsigned char *)&rsd;
    for (unsigned long i = 0; i < sizeof(rsd); i++) rsz[i] = 0;
    rsd.FillMode = 3; // SOLID
    rsd.CullMode = 1; // NONE
    rsd.DepthClipEnable = 1;
    void *rs = 0;
    gr = ((FnCreateRaster)vfn(dev, 22))(dev, &rsd, &rs);
    printf("CreateRasterizerState rc=%x rs=%p\n", (unsigned)gr, rs);
    if (gr != 0 || !rs) ExitProcess(1);

    DepthStencilDesc dsd;
    unsigned char *dsz = (unsigned char *)&dsd;
    for (unsigned long i = 0; i < sizeof(dsd); i++) dsz[i] = 0;
    dsd.DepthEnable = 1;
    dsd.DepthWriteMask = 1; // ALL
    dsd.DepthFunc = 2; // LESS
    dsd.StencilReadMask = 0xff;
    dsd.StencilWriteMask = 0xff;
    void *dss = 0;
    gr = ((FnCreateDSS)vfn(dev, 21))(dev, &dsd, &dss);
    printf("CreateDepthStencilState rc=%x dss=%p\n", (unsigned)gr, dss);
    if (gr != 0 || !dss) ExitProcess(1);

    void *vs = 0, *ps = 0, *layout = 0;
    gr = ((FnCreateVS)vfn(dev, 12))(dev, D3D11_VertexShader, sizeof(D3D11_VertexShader), 0, &vs);
    printf("CreateVertexShader rc=%x vs=%p\n", (unsigned)gr, vs);
    if (gr != 0 || !vs) ExitProcess(1);
    gr = ((FnCreatePS)vfn(dev, 15))(dev, D3D11_PixelShader_Textures, sizeof(D3D11_PixelShader_Textures), 0, &ps);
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

    // Cube: 6 faces x 4 vertices, 36 uint16 indices.
    TriVertex verts[24];
    set_face(verts, 0,  -0.5f, -0.5f,  0.5f,  -0.5f,  0.5f,  0.5f,   0.5f,  0.5f,  0.5f,   0.5f, -0.5f,  0.5f); // front
    set_face(verts, 4,   0.5f, -0.5f, -0.5f,   0.5f,  0.5f, -0.5f,  -0.5f,  0.5f, -0.5f,  -0.5f, -0.5f, -0.5f); // back
    set_face(verts, 8,  -0.5f,  0.5f,  0.5f,  -0.5f,  0.5f, -0.5f,  -0.5f, -0.5f, -0.5f,  -0.5f, -0.5f,  0.5f); // left
    set_face(verts, 12,  0.5f, -0.5f,  0.5f,   0.5f, -0.5f, -0.5f,   0.5f,  0.5f, -0.5f,   0.5f,  0.5f,  0.5f); // right
    set_face(verts, 16, -0.5f,  0.5f,  0.5f,   0.5f,  0.5f,  0.5f,   0.5f,  0.5f, -0.5f,  -0.5f,  0.5f, -0.5f); // top
    set_face(verts, 20, -0.5f, -0.5f, -0.5f,   0.5f, -0.5f, -0.5f,   0.5f, -0.5f,  0.5f,  -0.5f, -0.5f,  0.5f); // bottom
    unsigned short idx[36];
    for (int f = 0; f < 6; f++) {
        int b = f * 4;
        idx[f * 6 + 0] = (unsigned short)(b + 0);
        idx[f * 6 + 1] = (unsigned short)(b + 1);
        idx[f * 6 + 2] = (unsigned short)(b + 2);
        idx[f * 6 + 3] = (unsigned short)(b + 0);
        idx[f * 6 + 4] = (unsigned short)(b + 2);
        idx[f * 6 + 5] = (unsigned short)(b + 3);
    }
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

    BufferDesc ibd;
    unsigned char *ibz = (unsigned char *)&ibd;
    for (unsigned long i = 0; i < sizeof(ibd); i++) ibz[i] = 0;
    ibd.ByteWidth = sizeof(idx);
    ibd.Usage = 0;
    ibd.BindFlags = 2;
    SubresourceData sib;
    sib.pSysMem = idx; sib.SysMemPitch = 0; sib.SysMemSlicePitch = 0;
    void *ib = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &ibd, &sib, &ib);
    printf("CreateIndexBuffer rc=%x ib=%p\n", (unsigned)gr, ib);
    if (gr != 0 || !ib) ExitProcess(1);

    // Second vertex buffer: same cube, green tint, drawn last behind the spinning cube
    // to prove the depth test rejects farther fragments.
    TriVertex gverts[24];
    for (int i = 0; i < 24; i++) { gverts[i] = verts[i]; gverts[i].r = 0.0f; gverts[i].g = 1.0f; gverts[i].b = 0.0f; }
    SubresourceData sgv;
    sgv.pSysMem = gverts; sgv.SysMemPitch = 0; sgv.SysMemSlicePitch = 0;
    void *vb_green = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &bd, &sgv, &vb_green);
    printf("CreateVertexBuffer(green) rc=%x vb=%p\n", (unsigned)gr, vb_green);
    if (gr != 0 || !vb_green) ExitProcess(1);

    // Dynamic constant buffer: model + projection (128 bytes), updated per draw.
    BufferDesc cbd;
    unsigned char *cbz = (unsigned char *)&cbd;
    for (unsigned long i = 0; i < sizeof(cbd); i++) cbz[i] = 0;
    cbd.ByteWidth = 128;
    cbd.Usage = 2; // DYNAMIC
    cbd.BindFlags = 4;
    cbd.CPUAccessFlags = 0x10000;
    void *cb = 0;
    gr = ((FnCreateBuf)vfn(dev, 3))(dev, &cbd, 0, &cb);
    printf("CreateConstantBuffer rc=%x cb=%p\n", (unsigned)gr, cb);
    if (gr != 0 || !cb) ExitProcess(1);

    float proj[16];
    mat_perspective(proj, 1.04719755f, 960.0f / 540.0f, 0.5f, 10.0f);

    unsigned int stride = sizeof(TriVertex), offset = 0;
    float viewport[6] = { 0.0f, 0.0f, 960.0f, 540.0f, 0.0f, 1.0f };
    int scissor[4] = { 0, 0, 960, 540 };
    ((FnRSSetViewports)vfn(ctx, 44))(ctx, 1, viewport);
    ((FnRSSetScissorRects)vfn(ctx, 45))(ctx, 1, scissor);
    float color[4] = { 0.1f, 0.15f, 0.2f, 1.0f };
    const int frames = 120;
    unsigned last_center = 0, last_corner = 0;
    long long freq = 0, t0 = 0, t1 = 0, tdraw = 0, trec = 0;
    QueryPerformanceFrequency(&freq);
    for (int f = 0; f < 130; f++) {
        long long td0 = 0, td1 = 0;
        QueryPerformanceCounter(&td0);
        float angle = (float)f * 0.03f;
        float ry[16], rx[16], tr[16], m[16], model[16];
        mat_rot_y(ry, angle);
        mat_rot_x(rx, angle * 0.7f);
        mat_mul(m, ry, rx);
        mat_translate(tr, 0.0f, 0.0f, 2.0f);
        mat_mul(model, m, tr);

        ((FnClearRTV)vfn(ctx, 50))(ctx, rtv, color);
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

        unsigned char mp[24];
        for (int i = 0; i < 24; i++) mp[i] = 0;
        if (((FnMap)vfn(ctx, 14))(ctx, cb, 0, 4, 0, mp) == 0) {
            float *dst = *(float **)mp;
            for (int i = 0; i < 16; i++) dst[i] = model[i];
            for (int i = 0; i < 16; i++) dst[16 + i] = proj[i];
            ((FnUnmap)vfn(ctx, 15))(ctx, cb, 0);
        }
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &cb);
        ((FnDrawIndexed)vfn(ctx, 12))(ctx, 36, 0, 0);

        // Second cube, orbiting to the right with a different rotation.
        float ry2[16], rx2[16], tr2[16], m2[16], model2[16];
        mat_rot_y(ry2, -angle * 1.3f);
        mat_rot_x(rx2, angle * 0.5f);
        mat_mul(m2, ry2, rx2);
        mat_translate(tr2, 0.95f, 0.0f, 2.6f);
        mat_mul(model2, m2, tr2);
        for (int i = 0; i < 24; i++) mp[i] = 0;
        if (((FnMap)vfn(ctx, 14))(ctx, cb, 0, 4, 0, mp) == 0) {
            float *dst = *(float **)mp;
            for (int i = 0; i < 16; i++) dst[i] = model2[i];
            for (int i = 0; i < 16; i++) dst[16 + i] = proj[i];
            ((FnUnmap)vfn(ctx, 15))(ctx, cb, 0);
        }
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &cb);
        ((FnDrawIndexed)vfn(ctx, 12))(ctx, 36, 0, 0);

        // Static green cube behind cube 1: depth test must keep cube 1's pixels.
        float model3[16];
        mat_translate(model3, 0.0f, 0.0f, 3.0f);
        for (int i = 0; i < 24; i++) mp[i] = 0;
        if (((FnMap)vfn(ctx, 14))(ctx, cb, 0, 4, 0, mp) == 0) {
            float *dst = *(float **)mp;
            for (int i = 0; i < 16; i++) dst[i] = model3[i];
            for (int i = 0; i < 16; i++) dst[16 + i] = proj[i];
            ((FnUnmap)vfn(ctx, 15))(ctx, cb, 0);
        }
        ((FnIASetVB)vfn(ctx, 18))(ctx, 0, 1, &vb_green, &stride, &offset);
        ((FnVSSetCB)vfn(ctx, 7))(ctx, 0, 1, &cb);
        ((FnDrawIndexed)vfn(ctx, 12))(ctx, 36, 0, 0);
        long long tr1 = 0;
        QueryPerformanceCounter(&tr1);
        if (f >= 10) trec += tr1 - td0;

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
        // Pump the message queue like a real app (lysis PeekMessageA is headless).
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
