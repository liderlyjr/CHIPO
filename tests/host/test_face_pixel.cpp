// Pixel-art face (CHIPO_FACE_PIXEL=1): eyes only, everything snapped to a grid, and the screen barely repaints.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include "chipo_face.h"
static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++g_failures; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static uint32_t g_now = 1000;
static uint32_t FakeTick() { return g_now; }
static uint8_t g_buf[480 * 40 * 4];
static long g_px = 0;
static void Flush(lv_display_t* d, const lv_area_t* a, uint8_t*) { g_px += (long)(a->x2 - a->x1 + 1) * (a->y2 - a->y1 + 1); lv_display_flush_ready(d); }
using State = ChipoFace::State;
int main() {
    static_assert(CHIPO_FACE_PIXEL == 1, "this test is for the pixel face");
    lv_init();
    lv_tick_set_cb(FakeTick);
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_buffers(d, g_buf, nullptr, sizeof(g_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, Flush);
    ChipoFace f;
    f.SetIdleQuirks(false);
    CHECK(f.Start(lv_screen_active()), "Start");
    const State states[] = {State::Idle, State::Listening, State::Thinking, State::Speaking, State::Connecting, State::Error, State::Sleep};
    for (State s : states) {
        f.SetState(s);
        for (int i = 0; i < 200; ++i) {
            g_now += 40;
            f.Step(g_now);
            lv_timer_handler();
            const auto dbg = f.Debug();
            const int cell = std::max(4, static_cast<int>(std::lround(dbg.face_scale * 6.0f)));
            CHECK(dbg.px_eye_w % cell == 0 && dbg.px_eye_h % cell == 0 && dbg.px_right_eye_h % cell == 0,
                  "state %d step %d: eye %dx%d not on the %d px grid", static_cast<int>(s), i, dbg.px_eye_w, dbg.px_eye_h, cell);
            CHECK(dbg.px_eye_h >= cell, "eyes never vanish");
        }
        g_px = 0;
        for (int i = 0; i < 100; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
        std::printf("state %d: %ld px per step\n", static_cast<int>(s), g_px / 100);
        if (s == State::Idle) CHECK(g_px / 100 < 9000, "idle pixel face repaints too much: %ld", g_px / 100);
    }
    {   // every emotion has its own shape, and the calm eyes stay plain blocks
        f.SetState(State::Idle);
        for (int i = 0; i < 60; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
        CHECK(f.Debug().px_eye_cuts == 0, "calm eyes are whole blocks (%d cuts)", f.Debug().px_eye_cuts);
        for (const char* name : {"happy", "loving", "sad", "angry", "surprised"}) {
            f.ShowEmotionByName(name, 3000);
            for (int i = 0; i < 30; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
            CHECK(f.Debug().px_eye_cuts > 0, "%s changes the shape of the eyes", name);
            for (int i = 0; i < 100; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
            CHECK(f.Debug().px_eye_cuts == 0, "%s is over: whole blocks again", name);
        }
    }
    {   // the eyes follow the finger, gliding: no jump of a whole block between two steps
        int last = f.Debug().px_left_eye_x, first = last, biggest = 0;
        for (int i = 0; i < 40; ++i) {
            f.LookAt(1.0f, 0.0f);  // sent while the finger is down
            g_now += 33; f.Step(g_now); lv_timer_handler();
            const int x = f.Debug().px_left_eye_x;
            biggest = std::max(biggest, std::abs(x - last));
            last = x;
        }
        CHECK(last - first > 12, "the eyes look towards the finger (%d px)", last - first);
        CHECK(biggest <= 24, "and glide there (biggest step %d px)", biggest);
        f.StopLookAt();
        for (int i = 0; i < 60; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
    }
    {   // tipped over and stood up again: it comes back dizzy, then cross, then calm
        static float roll = 0;
        f.SetTiltSource([](ImuSample* s) {
            s->x = std::sin(roll * 0.0174533f); s->y = std::cos(roll * 0.0174533f); s->z = 0;
            return true;
        });
        auto run = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 33) { g_now += 33; f.Step(g_now); lv_timer_handler(); } };
        auto tip = [&](float to, uint32_t ms) { const float from = roll; for (uint32_t t = 0; t <= ms; t += 33) { roll = from + (to - from) * t / ms; run(33); } roll = to; };
        run(4000);
        CHECK(f.Debug().tilt_calibrated && f.Debug().fall_bits == 0, "standing calm");
        tip(80, 400);
        run(1200);
        CHECK(f.Debug().fell && std::abs(f.Debug().px_left_eye_x) > 300, "it fell off the screen (%d)", f.Debug().px_left_eye_x);
        tip(0, 400);
        run(1200);
        auto d = f.Debug();
        CHECK(d.mood == ChipoFace::Mood::Dizzy && d.px_eye_cuts == 8 && d.fall_bits > 0, "back and dizzy: spirals (%d cuts) and stars (%d)", d.px_eye_cuts, d.fall_bits);
        CHECK(!d.annoyed, "not cross yet");
        run(1900);
        d = f.Debug();
        CHECK(d.mood == ChipoFace::Mood::Normal && d.annoyed && d.px_eye_cuts > 0 && d.fall_bits > 0, "then cross, with steam (mood %d, annoyed %d)", (int)d.mood, d.annoyed);
        const long before = g_px;
        run(990);
        std::printf("   cross: %ld px per step\n", (g_px - before) / 30);
        run(2500);
        d = f.Debug();
        CHECK(!d.annoyed && d.fall_bits == 0 && d.px_eye_cuts == 0, "and calm again");
        tip(-80, 400); run(1200); tip(0, 400);
        CHECK(f.Debug().fall_streak == 2, "the second fall in a row makes it crosser (%d)", f.Debug().fall_streak);
        run(5500);
        CHECK(f.Debug().annoyed, "for longer");
        run(2500);
        CHECK(!f.Debug().annoyed, "but not for ever");
        roll = 50; run(200); roll = 0; run(1500);
        CHECK(f.Debug().fall_streak <= 2 && !f.Debug().annoyed, "a short knock is not a fall");
        f.SetTiltSource(nullptr);
        run(500);
    }
    {   // car mode: shades, scenery and the wheel react to curves, braking and bumps without flooding the display
        f.SetState(State::Idle);
        f.SetDriveMode(true);
        for (int i = 0; i < 100; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }  // shades slide in
        CHECK(f.DriveMode(), "drive mode on");
        g_px = 0;
        long worst = 0;
        for (int i = 0; i < 300; ++i) {
            f.SetDriveLean(std::sin(static_cast<float>(i) * 0.05f));
            if (i % 60 == 10) f.DriveReact(ChipoFace::DriveReaction::Brake, 0.8f);
            if (i % 60 == 30) f.DriveReact(ChipoFace::DriveReaction::Bump, 0.9f);
            if (i % 60 == 50) f.DriveReact(ChipoFace::DriveReaction::Accelerate, 0.7f);
            g_now += 40;
            const long before = g_px;
            f.Step(g_now);
            lv_timer_handler();
            if (g_px - before > worst) worst = g_px - before;
        }
        std::printf("drive: %ld px per step, worst step %ld\n", g_px / 300, worst);
        CHECK(g_px / 300 < 40000, "drive pixel face repaints too much: %ld", g_px / 300);
        f.SetDriveMode(false);
        for (int i = 0; i < 100; ++i) { g_now += 40; f.Step(g_now); lv_timer_handler(); }
    }
    f.Stop();
    std::printf(g_failures ? "FACE PIXEL TESTS FAILED\n" : "ALL FACE PIXEL TESTS PASSED\n");
    return g_failures ? 1 : 0;
}
