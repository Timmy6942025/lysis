// sdl_render.c — x86-64 Linux SDL2 renderer sample (clear + fill rect + present).
// Under lysis the SDL2 imports are thunked to the host libSDL2.dylib; the native arm64
// build links the same host library directly and is the fps baseline.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef NATIVE_MACOS
static long lysis_dyn_rss_kib(void) { return 0; }
static long lysis_dyn_peak_rss_kib(void) { return 0; }
#else
extern long lysis_dyn_rss_kib(void);
extern long lysis_dyn_peak_rss_kib(void);
#endif

#define WIN_W 960
#define WIN_H 540

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}

int main(int argc, char **argv) {
    int frames = 300;
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--frames")) frames = atoi(argv[i + 1]);

    long rss0 = lysis_dyn_rss_kib();
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("lysis sdl_render", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WIN_W, WIN_H, SDL_WINDOW_SHOWN);
    if (!win) {
        printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) {
        printf("SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 3;
    }
    SDL_RendererInfo info;
    memset(&info, 0, sizeof info);
    SDL_GetRendererInfo(ren, &info);
    printf("RENDERER %s\n", info.name ? info.name : "?");
    SDL_Rect rect = { 330, 170, 300, 200 };
    long rss1 = lysis_dyn_rss_kib();
    uint64_t t0 = now_us();
    int shown = 0;
    int quit = 0;
    for (int f = 0; f < frames && !quit; f++) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) quit = 1;
        }
        SDL_SetRenderDrawColor(ren, (Uint8)(40 + (f % 160)), 64, 140, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderDrawColor(ren, 240, 200, 40, 255);
        SDL_RenderFillRect(ren, &rect);
        SDL_RenderPresent(ren);
        shown++;
    }
    uint64_t t1 = now_us();
    uint32_t px = 0;
    SDL_Rect rr = { WIN_W / 2, WIN_H / 2, 1, 1 };
    if (SDL_RenderReadPixels(ren, &rr, SDL_PIXELFORMAT_ARGB8888, &px, 4) != 0) px = 0;
    uint64_t dt = t1 > t0 ? t1 - t0 : 1;
    uint64_t fps100 = ((uint64_t)shown * 1000000ull * 100ull) / dt;
    long rss2 = lysis_dyn_rss_kib();
    printf("PIXEL %08x\n", (unsigned)px);
    printf("RESULT frames=%d us=%llu fps_x100=%llu\n", shown, (unsigned long long)dt, (unsigned long long)fps100);
    printf("RSS_KIB start=%ld renderer=%ld end=%ld peak=%ld\n", rss0, rss1, rss2, lysis_dyn_peak_rss_kib());
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
