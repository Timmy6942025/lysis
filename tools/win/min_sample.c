// Minimal Windows PE sample: GetStdHandle + WriteFile + ExitProcess.
__declspec(dllimport) unsigned long __stdcall WriteFile(void *h, const void *buf, unsigned long len, unsigned long *written, void *ov);
__declspec(dllimport) void __stdcall ExitProcess(unsigned int code);
__declspec(dllimport) void * __stdcall GetStdHandle(unsigned long n);
static const char msg[] = "hello from windows pe\n";
void mainCRTStartup(void) {
    unsigned long wrote = 0;
    WriteFile(GetStdHandle((unsigned long)-11), msg, sizeof(msg) - 1, &wrote, 0);
    ExitProcess(42);
}
