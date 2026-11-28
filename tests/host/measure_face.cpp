// Pixel-cost probe: how many pixels LVGL redraws/flushes per face Step, per state.
#include <chrono>
#include <cstdio>
#include "chipo_face.h"
static uint32_t g_now = 1000;
static uint32_t FakeTick() { return g_now; }
static uint8_t g_buf[480 * 40 * 4];
static long g_px = 0, g_flushes = 0;
static void Flush(lv_display_t* d, const lv_area_t* a, uint8_t*) {
    g_px += (long)(a->x2 - a->x1 + 1) * (a->y2 - a->y1 + 1); ++g_flushes;
    lv_display_flush_ready(d);
}
using State = ChipoFace::State;
static void Run(ChipoFace& f, const char* name, State s, int steps) {
    f.SetState(s);
    for (int i = 0; i < 60; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }  // settle
    g_px = g_flushes = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < steps; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
    double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / steps;
    std::printf("%-11s %8ld px/step  (%.1f%% of 230400)  %.1f flushes/step  %.0f us CPU/step\n", name,
                g_px / steps, 100.0 * g_px / steps / 230400.0, (double)g_flushes / steps, us);
}
int main() {
    lv_init();
    lv_tick_set_cb(FakeTick);
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_buffers(d, g_buf, nullptr, sizeof(g_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, Flush);
    ChipoFace f;
    f.SetIdleQuirks(false);
    f.Start(lv_screen_active());
    for (int i = 0; i < 10; ++i) { g_now += 40; lv_timer_handler(); }
    Run(f, "Idle", State::Idle, 150);
    Run(f, "Listening", State::Listening, 150);
    Run(f, "Thinking", State::Thinking, 150);
    Run(f, "Speaking", State::Speaking, 150);
    Run(f, "Connecting", State::Connecting, 150);
    Run(f, "Error", State::Error, 150);
    return 0;
}
