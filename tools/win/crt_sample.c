// Minimal CRT-startup Windows PE sample: mainCRTStartup -> main -> printf -> exit.
// Dynamically imports ucrtbase.dll (served by lysis.win32 exports).
__declspec(dllimport) int printf(const char *fmt, ...);
__declspec(dllimport) void *malloc(unsigned long long);
__declspec(dllimport) void free(void *);
__declspec(dllimport) void exit(int);

static int sum(int n) {
    int s = 0;
    for (int i = 1; i <= n; i++) s += i;
    return s;
}

int main(int argc, char **argv) {
    char *p = (char *)malloc(64);
    if (!p) return 3;
    p[0] = 'o'; p[1] = 'k'; p[2] = 0;
    printf("hello from crt main: %s argc=%d sum=%d hex=%x\n", p, argc, sum(10), 0xbeef);
    free(p);
    return 7;
}

void mainCRTStartup(void) {
    int rc = main(0, 0);
    exit(rc);
}
