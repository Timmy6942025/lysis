// sdl_gl.c — x86-64 Linux SDL2 + OpenGL sample (glViewport/glClearColor/glClear + swap).
// Guest gl* imports are thunked to the host OpenGL.framework; the native arm64 build
// links the same framework directly.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef unsigned int GLenum;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;

extern void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
extern void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
extern void glClear(GLbitfield mask);
extern void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *data);
extern GLenum glGetError(void);
extern const unsigned char *glGetString(GLenum name);

#ifdef NATIVE_MACOS
static long lysis_dyn_rss_kib(void) { return 0; }
static long lysis_dyn_peak_rss_kib(void) { return 0; }
#else
extern long lysis_dyn_rss_kib(void);
extern long lysis_dyn_peak_rss_kib(void);
#endif

#define WIN_W 960
#define WIN_H 540
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}

int main(int argc, char **argv) {
    int frames = 300;
    int vsync = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--vsync")) vsync = 1;
    }
    long rss0 = lysis_dyn_rss_kib();
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_Window *win = SDL_CreateWindow("lysis sdl_gl", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WIN_W, WIN_H, SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
    if (!win) {
        printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        printf("SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 3;
    }
    SDL_GL_MakeCurrent(win, ctx);
    SDL_GL_SetSwapInterval(vsync ? 1 : 0);
    printf("GL_VERSION %s\n", (const char *)glGetString(0x1F02));
    glViewport(0, 0, WIN_W, WIN_H);
    long rss1 = lysis_dyn_rss_kib();
    uint64_t t0 = now_us();
    int shown = 0;
    int quit = 0;
    unsigned char px[4] = {0, 0, 0, 0};
    for (int f = 0; f < frames && !quit; f++) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) quit = 1;
        }
        float phase = (float)(f % 160) / 160.0f;
        glClearColor(0.15f + 0.5f * phase, 0.25f, 0.55f - 0.3f * phase, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (f == frames - 1) glReadPixels(WIN_W / 2, WIN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        SDL_GL_SwapWindow(win);
        shown++;
    }
    uint64_t t1 = now_us();
    uint64_t dt = t1 > t0 ? t1 - t0 : 1;
    uint64_t fps100 = ((uint64_t)shown * 1000000ull * 100ull) / dt;
    long rss2 = lysis_dyn_rss_kib();
    printf("PIXEL %02x%02x%02x%02x\n", px[0], px[1], px[2], px[3]);
    printf("RESULT frames=%d us=%llu fps_x100=%llu\n", shown, (unsigned long long)dt, (unsigned long long)fps100);
    printf("RSS_KIB start=%ld ctx=%ld end=%ld peak=%ld\n", rss0, rss1, rss2, lysis_dyn_peak_rss_kib());
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
