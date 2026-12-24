// d3d11_clear.c — minimal D3D11 clear+present sample for the DXVK routing path.
// Imports D3D11CreateDeviceAndSwapChain from d3d11.dll (routed to dxvk_d3d11.dll when the
// guest DLL loader is active; today it hits the lysis unresolved-import fallback).
__declspec(dllimport) int printf(const char *, ...);
__declspec(dllimport) void ExitProcess(unsigned int);
__declspec(dllimport) void *CreateWindowExA(unsigned int, const char *, const char *, unsigned int, int, int, int, int, void *, void *, void *, void *);
__declspec(dllimport) int ShowWindow(void *, int);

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

__declspec(dllimport) int D3D11CreateDeviceAndSwapChain(
    void *adapter, unsigned int driver_type, void *software, unsigned int flags,
    const unsigned int *feature_levels, unsigned int num_levels, unsigned int sdk_version,
    const DxgiSwapChainDesc *swap_desc, void **swap_chain, void **device,
    unsigned int *feature_level, void **context);

__declspec(dllimport) int printf(const char *, ...);
__declspec(dllimport) int QueryPerformanceCounter(long long *);
__declspec(dllimport) int QueryPerformanceFrequency(long long *);

typedef struct { unsigned int Data1; unsigned short Data2; unsigned short Data3; unsigned char Data4[8]; } Guid;

static void *vfn(void *obj, unsigned idx) {
    return ((void ***)obj)[0][idx];
}

typedef long (*FnPresent)(void *, unsigned, unsigned);
typedef long (*FnGetBuffer)(void *, unsigned, const Guid *, void **);
typedef long (*FnCreateRTV)(void *, void *, const void *, void **);
typedef long (*FnCreateTex2D)(void *, const void *, const void *, void **);
typedef void (*FnClearRTV)(void *, void *, const float *);
typedef void (*FnCopyRes)(void *, void *, void *);
typedef long (*FnMap)(void *, void *, unsigned, unsigned, unsigned, void *);
typedef void (*FnUnmap)(void *, void *, unsigned);

typedef struct {
    unsigned int Width, Height, MipLevels, ArraySize, Format;
    unsigned int SampleCount, SampleQuality;
    unsigned int Usage, BindFlags, CPUAccessFlags, MiscFlags;
} Tex2DDesc;

static const Guid IID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}
};

int _fltused = 1;

void mainCRTStartup(void) {
    void *hwnd = CreateWindowExA(0, "lysis", "d3d11", 0x00CF0000u, 20, 20, 960, 540, 0, 0, 0, 0);
    ShowWindow(hwnd, 5);
    DxgiSwapChainDesc sd;
    unsigned char *z = (unsigned char *)&sd;
    for (unsigned long i = 0; i < sizeof(sd); i++) z[i] = 0;
    sd.BufferDesc.Width = 960;
    sd.BufferDesc.Height = 540;
    sd.BufferDesc.Format = 28; // DXGI_FORMAT_R8G8B8A8_UNORM
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = 0x20; // DXGI_USAGE_RENDER_TARGET_OUTPUT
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
    printf("GetBuffer rc=%x back=%p\n", (unsigned)gr, back);
    if (gr != 0 || !back) ExitProcess(1);

    void *rtv = 0;
    gr = ((FnCreateRTV)vfn(dev, 9))(dev, back, 0, &rtv);
    printf("CreateRenderTargetView rc=%x rtv=%p\n", (unsigned)gr, rtv);
    if (gr != 0 || !rtv) ExitProcess(1);

    Tex2DDesc td;
    unsigned char *tz = (unsigned char *)&td;
    for (unsigned long i = 0; i < sizeof(td); i++) tz[i] = 0;
    td.Width = 960;
    td.Height = 540;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = 28;       /* DXGI_FORMAT_R8G8B8A8_UNORM */
    td.SampleCount = 1;
    td.Usage = 3;         /* D3D11_USAGE_STAGING */
    td.CPUAccessFlags = 0x20000; /* D3D11_CPU_ACCESS_READ */
    void *staging = 0;
    gr = ((FnCreateTex2D)vfn(dev, 5))(dev, &td, 0, &staging);
    printf("CreateTexture2D rc=%x staging=%p\n", (unsigned)gr, staging);
    if (gr != 0 || !staging) ExitProcess(1);

    long long freq = 0, t0 = 0, t1 = 0;
    QueryPerformanceFrequency(&freq);
    float color[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
    const int frames = 120;
    unsigned last_px = 0;
    long last_map = 0;
    for (int f = 0; f < frames; f++) {
        ((FnClearRTV)vfn(ctx, 50))(ctx, rtv, color);
        ((FnCopyRes)vfn(ctx, 47))(ctx, staging, back);
        if (f == 0) {
            unsigned char *m = (unsigned char *)&last_map;
            m = m;
        }
        unsigned char mp[16];
        unsigned char *mz = mp;
        for (int i = 0; i < 16; i++) mz[i] = 0;
        long mr = 1;
        for (int tries = 0; tries < 100 && mr != 0; tries++) {
            mr = ((FnMap)vfn(ctx, 14))(ctx, staging, 0, 1, 0, mp);
        }
        last_map = mr;
        if (mr == 0) {
            void *pdata = *(void **)mp;
            unsigned char *px = (unsigned char *)pdata;
            last_px = ((unsigned)px[0] << 16) | ((unsigned)px[1] << 8) | (unsigned)px[2];
            ((FnUnmap)vfn(ctx, 15))(ctx, staging, 0);
        }
        long pr = ((FnPresent)vfn(swap, 8))(swap, 0, 0);
        if (f == 0) printf("Present rc=%x\n", (unsigned)pr);
        if (f == 0) QueryPerformanceCounter(&t0);
    }
    QueryPerformanceCounter(&t1);
    printf("Map rc=%x\n", (unsigned)last_map);
    printf("PIXEL %06x\n", last_px);
    double dt = (double)(t1 - t0) / (double)freq;
    double fps = (double)frames / dt;
    printf("FPS %.2f frames=%d dt=%.4f\n", fps, frames, dt);
    ExitProcess(0);
}
