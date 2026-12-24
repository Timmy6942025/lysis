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
    ExitProcess(rc == 0 && swap && dev ? 0 : 1);
}
