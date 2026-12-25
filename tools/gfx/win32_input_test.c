// win32_input_test.c — end-to-end Win32 input/message test for the lysis user32 layer.
// Registers a window class with a wndProc, creates a window, pumps PeekMessageA /
// TranslateMessage / DispatchMessageA for a few hundred iterations and prints every
// message the wndProc receives plus the keyboard/capture/clip state. Run under lysis with
// LYSIS_WM_SCRIPT to inject synthetic AppKit key/mouse events, e.g.
//   LYSIS_WM_SCRIPT="5:k:36:1,6:k:36:0,8:m:100:200,10:d:150:250,11:u:150:250" \
//     ./lysis run tools/gfx/out/win32_input_test.exe
__declspec(dllimport) int printf(const char *, ...);
__declspec(dllimport) void ExitProcess(unsigned int);
__declspec(dllimport) int fflush(void *);
__declspec(dllimport) void Sleep(unsigned int);
__declspec(dllimport) int RegisterClassExA(const void *);
__declspec(dllimport) void *CreateWindowExA(unsigned int, const char *, const char *, unsigned int, int, int, int, int, void *, void *, void *, void *);
__declspec(dllimport) int ShowWindow(void *, int);
__declspec(dllimport) int PeekMessageA(void *, void *, unsigned, unsigned, unsigned);
__declspec(dllimport) int TranslateMessage(const void *);
__declspec(dllimport) long long DispatchMessageA(const void *);
__declspec(dllimport) long long DefWindowProcA(void *, unsigned, unsigned long long, long long);
__declspec(dllimport) void PostQuitMessage(int);
__declspec(dllimport) void *SetCapture(void *);
__declspec(dllimport) void *GetCapture(void);
__declspec(dllimport) int ReleaseCapture(void);
__declspec(dllimport) int ClipCursor(const void *);
__declspec(dllimport) int GetClipCursor(void *);
__declspec(dllimport) int SetCursorPos(int, int);
__declspec(dllimport) int GetCursorPos(void *);
__declspec(dllimport) short GetKeyState(int);
__declspec(dllimport) short GetAsyncKeyState(int);

typedef struct { long long hwnd; unsigned int message; unsigned int pad; unsigned long long wparam; long long lparam; unsigned int time; int pt_x; int pt_y; } Msg;
typedef struct { int left, top, right, bottom; } Rect;
typedef struct { int x, y; } Point;

static int s_KeyDown = 0, s_KeyUp = 0, s_Char = 0, s_Mouse = 0, s_LDown = 0, s_LUp = 0;

static long long wndProc(void *hwnd, unsigned msg, unsigned long long wParam, long long lParam)
{
    switch (msg)
    {
    case 0x0100:
        s_KeyDown++;
        printf("WNDPROC KEYDOWN vk=%x\n", (unsigned)wParam);
        fflush(0);
        return 0;
    case 0x0101:
        s_KeyUp++;
        printf("WNDPROC KEYUP vk=%x\n", (unsigned)wParam);
        fflush(0);
        return 0;
    case 0x0102:
        s_Char++;
        printf("WNDPROC CHAR ch=%x\n", (unsigned)wParam);
        fflush(0);
        return 0;
    case 0x0200:
        s_Mouse++;
        printf("WNDPROC MOUSEMOVE x=%u y=%u\n", (unsigned)(lParam & 0xffff), (unsigned)((lParam >> 16) & 0xffff));
        fflush(0);
        return 0;
    case 0x0201:
        s_LDown++;
        printf("WNDPROC LBUTTONDOWN x=%u y=%u\n", (unsigned)(lParam & 0xffff), (unsigned)((lParam >> 16) & 0xffff));
        fflush(0);
        return 0;
    case 0x0202:
        s_LUp++;
        printf("WNDPROC LBUTTONUP x=%u y=%u\n", (unsigned)(lParam & 0xffff), (unsigned)((lParam >> 16) & 0xffff));
        fflush(0);
        return 0;
    case 0x0010:
        printf("WNDPROC CLOSE\n");
        fflush(0);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

static void zero_mem(void *p, unsigned long n) { unsigned char *b = (unsigned char *)p; for (unsigned long i = 0; i < n; i++) b[i] = 0; }

void mainCRTStartup(void)
{
    // WNDCLASSEXA layout (x64): cbSize(4) style(4) lpfnWndProc(8) cbClsExtra(4) cbWndExtra(4)
    // hInstance(8) hIcon(8) hCursor(8) hbrBackground(8) lpszMenuName(8) lpszClassName(8) hIconSm(8)
    unsigned char wc[80];
    zero_mem(wc, sizeof(wc));
    *(unsigned int *)(wc + 0) = 80;
    *(void **)(wc + 8) = (void *)wndProc;
    *(const char **)(wc + 64) = "LysisInputTest";
    if (!RegisterClassExA(wc)) { printf("RegisterClassExA failed\n"); ExitProcess(1); }
    void *hwnd = CreateWindowExA(0, "LysisInputTest", "input test", 0x00CF0000u, 0, 0, 640, 400, 0, 0, 0, 0);
    if (!hwnd) { printf("CreateWindowExA failed\n"); ExitProcess(1); }
    ShowWindow(hwnd, 5);
    printf("WINDOW %p\n", hwnd);
    fflush(0);

    unsigned char msg[64];
    int pumps = 0;
    for (int i = 0; i < 400; i++) {
        while (PeekMessageA(msg, 0, 0, 0, 1) > 0) {
            TranslateMessage(msg);
            DispatchMessageA(msg);
        }
        pumps++;
        if (i == 4) {
            void *prev = SetCapture(hwnd);
            printf("CAPTURE prev=%p now=%p\n", prev, GetCapture());
            Rect r;
            r.left = 10; r.top = 20; r.right = 300; r.bottom = 400;
            ClipCursor(&r);
            Rect out;
            int on = GetClipCursor(&out);
            printf("CLIP on=%d rect=%d,%d,%d,%d\n", on, (int)out.left, (int)out.top, (int)out.right, (int)out.bottom);
            ClipCursor(0);
            printf("CLIP off=%d\n", GetClipCursor(&out));
            ReleaseCapture();
            printf("CAPTURE released=%p\n", GetCapture());
            Point pt;
            SetCursorPos(123, 456);
            GetCursorPos(&pt);
            printf("CURSOR %d,%d\n", (int)pt.x, (int)pt.y);
            fflush(0);
        }
        if (i == 20) {
            printf("KEYSTATE return=%x async=%x\n", (unsigned)(unsigned short)GetKeyState(0x0D), (unsigned)(unsigned short)GetAsyncKeyState(0x0D));
            fflush(0);
        }
        Sleep(1);
    }
    printf("SUMMARY pumps=%d keydown=%d keyup=%d char=%d mouse=%d ldown=%d lup=%d\n",
           pumps, s_KeyDown, s_KeyUp, s_Char, s_Mouse, s_LDown, s_LUp);
    fflush(0);
    ExitProcess(0);
}
