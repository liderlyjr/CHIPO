// CHIPO TOOLS on a real LVGL build: info strip, pomodoro ring, level, Gravity Ball, horizon, DrawPanel, subtitles. Simulated time.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "chipo_tools.h"

static int g_failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_failures; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// The linker (-Wl,--wrap=lv_timer_create) routes the component's calls here, so a test can make the timer fail.
static bool g_fail_timer = false;
extern "C" lv_timer_t* __real_lv_timer_create(lv_timer_cb_t cb, uint32_t period, void* user_data);
extern "C" lv_timer_t* __wrap_lv_timer_create(lv_timer_cb_t cb, uint32_t period, void* user_data) {
    return g_fail_timer ? nullptr : __real_lv_timer_create(cb, period, user_data);
}
static int CountTimers() {
    int n = 0;
    for (lv_timer_t* t = lv_timer_get_next(nullptr); t; t = lv_timer_get_next(t)) ++n;
    return n;
}

static uint32_t g_now = 1000;
static uint32_t FakeTick() { return g_now; }
static uint8_t g_buf[480 * 40 * 4];
static long g_px = 0;
static void Flush(lv_display_t* d, const lv_area_t* a, uint8_t*) { g_px += static_cast<long>(a->x2 - a->x1 + 1) * (a->y2 - a->y1 + 1); lv_display_flush_ready(d); }

struct Rig {
    ChipoTools tools;
    std::vector<std::string> clips, notes, emotions, saved;
    bool have_time = true, have_temp = true, calm = true, other = false, pomo = true, clips_exist = true, accents = false, hat = false;
    int hour = 9, minute = 41, temp = 21;
    float pomo_left = 0.6f;
    bool pomo_work = true;
    int shakes_forwarded = 0, prefetches = 0;
    bool Start() {
        ChipoTools::Hooks h;
        h.wall_time = [this](int* hh, int* mm) { if (!have_time) return false; *hh = hour; *mm = minute; return true; };
        h.temperature = [this](int* t) { if (!have_temp) return false; *t = temp; return true; };
        h.refresh_weather = [this] { ++prefetches; };
        h.pomodoro = [this](float* f, bool* w) { if (!pomo) return false; *f = pomo_left; *w = pomo_work; return true; };
        h.face_calm = [this] { return calm; };
        h.hat_on = [this] { return hat; };
        h.other_screen = [this] { return other; };
        h.emotion = [this](const char* e, uint32_t) { emotions.push_back(e); };
        h.play_clip = [this](const char* id) { if (!clips_exist) return false; clips.push_back(id); return true; };
        h.notify = [this](const char* t) { notes.push_back(t); };
        h.shake_other = [this](uint32_t) { ++shakes_forwarded; return true; };
        if (accents) h.text_font = [] { return &lv_font_montserrat_24; };
        h.load_flag = [](const char*, bool def) { return def; };
        h.save_flag = [this](const char* k, bool v) { saved.push_back(std::string(k) + (v ? "=1" : "=0")); };
        h.clock = [] { return g_now; };
        return tools.Start(lv_screen_active(), std::move(h));
    }
    void Run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 50) { g_now += 50; tools.Step(g_now); lv_timer_handler(); } }
    bool Played(const char* id) const { for (auto& c : clips) if (c == id) return true; return false; }
    // Feeds an accelerometer reading for `ms` at 50 Hz.
    void Accel(float x, float y, float z, uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 20) { g_now += 20; ImuSample s; s.x = x; s.y = y; s.z = z; tools.OnSample(s, g_now); }
    }
    void ShakeIt() {
        for (int i = 0; i < 14; ++i) { g_now += 100; ImuSample s; s.x = 0; s.y = 0; s.z = (i % 2) ? 0.1f : 2.3f; tools.OnSample(s, g_now); }
    }
};

static bool ValidUtf8(const char* s) {
    const auto* p = reinterpret_cast<const unsigned char*>(s);
    while (*p) {
        int n = *p < 0x80 ? 1 : (*p >> 5) == 6 ? 2 : (*p >> 4) == 14 ? 3 : (*p >> 3) == 30 ? 4 : 0;
        if (!n) return false;
        for (int i = 1; i < n; ++i) if ((p[i] & 0xC0) != 0x80) return false;
        p += n;
    }
    return true;
}

int main() {
    lv_init();
    lv_tick_set_cb(FakeTick);
    lv_rand_set_seed(77);
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_buffers(d, g_buf, nullptr, sizeof(g_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, Flush);

    std::printf("== info strip\n");
    {
        Rig r;
        CHECK(r.Start(), "start");
        auto dbg = r.tools.Debug();
        CHECK(!dbg.strip_visible && !dbg.ring_visible && dbg.tool == ChipoTools::Tool::None, "nothing at first");
        r.Run(1500);
        dbg = r.tools.Debug();
        CHECK(dbg.strip_visible && std::strcmp(dbg.time_text, "9:41 AM") == 0, "time shown: '%s'", dbg.time_text);
        CHECK(dbg.temp_visible && dbg.temp_c == 21, "temperature shown");
        r.minute = 5; r.hour = 23;
        r.Run(700);
        CHECK(std::strcmp(r.tools.Debug().time_text, "11:05 PM") == 0, "time follows the clock: '%s'", r.tools.Debug().time_text);
        CHECK(!r.tools.Debug().time_low, "the time is on top");
        r.hat = true;
        r.Run(700);
        CHECK(r.tools.Debug().time_low && r.tools.Debug().strip_visible, "with a hat on the time goes to the bottom");
        r.hat = false;
        r.Run(700);
        CHECK(!r.tools.Debug().time_low, "hat off: back on top");
        r.calm = false;
        r.Run(1500);
        CHECK(!r.tools.Debug().strip_visible && !r.tools.Debug().temp_visible, "hidden while CHIPO is busy");
        r.calm = true;
        r.Run(1500);
        CHECK(r.tools.Debug().strip_visible, "back when calm");
        r.other = true;
        r.Run(1500);
        CHECK(!r.tools.Debug().strip_visible, "hidden under another screen");
        r.other = false;
        r.Run(1500);
        r.have_time = false;
        r.Run(1500);
        CHECK(!r.tools.Debug().strip_visible && r.tools.Debug().time_text[0] == '\0', "no clock -> no time is invented");
        r.have_time = true;
        r.have_temp = false;
        r.Run(1500);
        CHECK(r.tools.Debug().strip_visible && !r.tools.Debug().temp_visible, "time without temperature when no weather");
        r.Run(20000);
        CHECK(r.prefetches == 1, "the weather is fetched quietly once after start-up (%d)", r.prefetches);
        r.Run(125000);
        CHECK(r.prefetches == 3, "no temperature: it tries again every minute (%d)", r.prefetches);
        r.have_temp = true;
        r.Run(61000);
        const int before = r.prefetches;
        r.Run(300000);
        CHECK(r.prefetches == before && r.tools.Debug().temp_visible, "with a temperature it waits 10 min (%d)", r.prefetches - before);
        CHECK(r.tools.OnVoiceText("oculta la información") && r.saved.back() == "tools_info=0", "voice hides the info and saves it");
        r.have_temp = true;
        r.Run(1500);
        CHECK(!r.tools.Debug().strip_visible, "info off");
        CHECK(r.tools.OnVoiceText("muestra la información") && r.saved.back() == "tools_info=1", "voice shows it again");
        r.Run(1500);
        CHECK(r.tools.Debug().strip_visible, "info on again");
        r.tools.Stop();
    }

    std::printf("== pomodoro ring\n");
    {
        Rig r;
        r.Start();
        r.Run(1500);
        auto dbg = r.tools.Debug();
        CHECK(dbg.ring_visible && dbg.ring_value == 600 && dbg.ring_work, "ring at 60%% work: %d", dbg.ring_value);
        r.pomo_left = 0.25f; r.pomo_work = false;
        r.Run(1200);
        dbg = r.tools.Debug();
        CHECK(dbg.ring_value == 250 && !dbg.ring_work, "break ring at 25%%: %d", dbg.ring_value);
        r.other = true;
        r.Run(1500);
        CHECK(!r.tools.Debug().ring_visible, "ring hidden under another screen");
        r.other = false;
        r.pomo = false;
        r.Run(1500);
        CHECK(!r.tools.Debug().ring_visible, "no pomodoro -> no ring");
        r.tools.Stop();
    }

    std::printf("== level\n");
    {
        Rig r;
        r.Start();
        CHECK(r.tools.OnVoiceText("pon el nivel") && r.tools.tool() == ChipoTools::Tool::Level && r.tools.screen_shown(), "level opens by voice");
        r.Accel(0, 1, 0, 400);  // standing up
        r.Run(200);
        CHECK(!r.tools.Debug().level_flat, "standing up is not flat");
        const float s = std::sin(4.0f * 0.0174533f), c = std::cos(4.0f * 0.0174533f);
        r.Accel(s, 0, c, 800);
        r.Run(600);
        auto dbg = r.tools.Debug();
        CHECK(dbg.level_flat && !dbg.level_ok && dbg.bubble_x > 15 && std::fabs(dbg.bubble_y) < 2 && std::fabs(dbg.angle_deg - 4.0f) < 0.3f,
              "4 degrees: bubble %.1f,%.1f angle %.2f", dbg.bubble_x, dbg.bubble_y, dbg.angle_deg);
        r.Accel(0.002f, -0.003f, 1.0f, 1200);
        r.Run(800);
        dbg = r.tools.Debug();
        CHECK(dbg.level_ok && std::fabs(dbg.bubble_x) < 3 && std::fabs(dbg.bubble_y) < 3, "level: %.1f,%.1f ok=%d", dbg.bubble_x, dbg.bubble_y, dbg.level_ok);
        CHECK(r.tools.OnVoiceText("cierra") && r.tools.tool() == ChipoTools::Tool::None && !r.tools.screen_shown(), "voice closes it");
        CHECK(!r.tools.OnVoiceText("cuál es el nivel de batería"), "battery level is not ours");
        r.tools.Stop();
    }

    std::printf("== Waveshare-style level calibration\\n");
    {
        Rig r;
        r.Start();
        r.tools.Open(ChipoTools::Tool::Level);
        r.Accel(0.0f, 0.0f, 1.0f, 400);
        CHECK(r.tools.CalibrateLevel(), "flat level starts calibration");
        CHECK(r.tools.Debug().level_calibrating, "calibration state is visible");
        r.Accel(0.0f, 0.0f, 1.0f, 4000);
        auto dbg = r.tools.Debug();
        CHECK(!dbg.level_calibrating && dbg.level_calibrated, "200 stable IMU samples complete calibration");
        r.Accel(0.0f, 0.0f, 1.0f, 300);
        r.Run(200);
        CHECK(std::fabs(r.tools.Debug().bubble_x) < 2.0f && std::fabs(r.tools.Debug().bubble_y) < 2.0f,
              "calibrated level remains centered");
        r.tools.Stop();
    }

    std::printf("== Gravity Ball and artificial horizon\n");
    {
        Rig r;
        r.Start();
        CHECK(r.tools.OnVoiceText("activa gravity ball") && r.tools.tool() == ChipoTools::Tool::GravityBall, "Gravity Ball opens by voice");
        // Gravity Ball needs its 200-sample stationary calibration before we tilt it.
        r.Accel(0.0f, 0.0f, 1.0f, 4000);
        r.Run(100);
        r.Accel(0.4f, 0.0f, 0.9165f, 3000);
        const float gravity_x_after_samples = r.tools.Debug().gravity_x;
        r.Run(300);
        auto dbg = r.tools.Debug();
        CHECK(std::fabs(dbg.gravity_x) > 1.0f, "Gravity Ball reacts to X-axis tilt through X displacement: %.1f", dbg.gravity_x);
        CHECK(std::fabs(dbg.gravity_x - gravity_x_after_samples) < 0.01f,
              "Gravitysphere integrates fresh IMU samples once, not the same sample on every UI tick");
        CHECK(r.tools.OnVoiceText("horizonte artificial") && r.tools.tool() == ChipoTools::Tool::Horizon, "artificial horizon opens by voice");
        r.Accel(0.5f, -0.866f, 0.0f, 4000);
        r.Run(250);
        dbg = r.tools.Debug();
        CHECK(std::fabs(dbg.horizon_roll) > 1.0f, "horizon follows roll: %.1f", dbg.horizon_roll);
        CHECK(r.tools.OnVoiceText("cierra") && r.tools.tool() == ChipoTools::Tool::None, "horizon closes cleanly");
        r.tools.Stop();
    }

    std::printf("== canvas\n");
    {
        Rig r;
        r.Start();
        CHECK(r.tools.OnVoiceText("vamos a dibujar") && r.tools.tool() == ChipoTools::Tool::Canvas, "canvas opens");
        r.tools.PenMove(10, 10);
        CHECK(r.tools.Debug().canvas_dots == 0, "moving without pressing draws nothing");
        r.tools.PenDown(100, 100);
        r.tools.PenMove(200, 140);
        r.tools.PenUp();
        const long dots = r.tools.Debug().canvas_dots;
        CHECK(dots > 100, "DrawPanel renders a rounded 10 px stroke: %ld", dots);
        r.tools.PenDown(-50, 700);  // off screen: must not crash or write
        r.tools.PenMove(900, -20);
        r.tools.PenUp();
        r.Run(300);
        // A fast stroke repaints its whole box at once, and a long drawing does not slow down.
        lv_refr_now(nullptr);
        g_px = 0;
        r.tools.PenDown(60, 60);
        r.tools.PenMove(300, 260);
        lv_refr_now(nullptr);
        CHECK(g_px >= 240 * 200, "the whole segment is repainted, not only its end (%ld px)", g_px);
        for (int i = 0; i < 3000; ++i) r.tools.PenMove(100 + (i * 7) % 280, 100 + (i * 3) % 200);
        lv_refr_now(nullptr);
        g_px = 0;
        r.tools.PenMove(120, 120);
        r.tools.PenMove(125, 122);
        lv_refr_now(nullptr);
        CHECK(g_px < 120000, "after 3000 points a stroke still repaints only its own box (%ld px)", g_px);
        r.tools.PenUp();
        r.Run(300);
        CHECK(r.tools.OnVoiceText("borra") && r.tools.Debug().canvas_dots == 0, "voice clears it");
        CHECK(r.tools.OnVoiceText("cierra") && r.tools.tool() == ChipoTools::Tool::None, "voice closes it");
        r.tools.PenDown(5, 5);
        CHECK(r.tools.Debug().canvas_dots == 0, "no pen when closed");
        r.tools.OnVoiceText("pizarra");
        r.tools.Close();
        r.tools.OnVoiceText("lienzo");
        r.tools.Close();
        r.tools.Stop();
    }

    std::printf("== hardware key opens the launcher\n");
    {
        Rig r;
        r.Start();
        std::vector<std::string> opened;
        r.tools.OnKey();
        CHECK(r.tools.tool() == ChipoTools::Tool::Menu, "key 1: launcher");
        r.tools.Close();
        r.tools.Open(ChipoTools::Tool::Menu);
        r.tools.OnKey();
        CHECK(r.tools.tool() == ChipoTools::Tool::None, "key 2: closed");
        r.tools.Open(ChipoTools::Tool::Level);
        r.tools.OnKey();
        CHECK(r.tools.tool() == ChipoTools::Tool::Menu, "key from an app returns to the launcher");
        r.tools.Open(ChipoTools::Tool::Canvas);
        r.tools.OnKey();
        r.tools.Open(ChipoTools::Tool::Level);
        CHECK(r.tools.tool() == ChipoTools::Tool::Level, "apps still open after the canvas");
        r.tools.Stop();
    }

    std::printf("== control panel (swipe down from the top edge)\n");
    {
        Rig r;
        r.Start();
        r.tools.Open(ChipoTools::Tool::Panel);
        CHECK(r.tools.tool() == ChipoTools::Tool::Panel, "panel opens");
        r.tools.OnKey();
        CHECK(r.tools.tool() == ChipoTools::Tool::None, "button closes the panel");
        r.tools.Open(ChipoTools::Tool::Panel);
        r.tools.Close();
        r.tools.Open(ChipoTools::Tool::Menu);
        r.tools.Close();
        r.tools.Stop();
    }

    std::printf("== subtitles\n");
    {
        Rig r;
        r.Start();
        r.tools.ShowSubtitle("Hola, ¿cómo estás?");
        CHECK(!r.tools.Debug().subtitle_visible, "off by default");
        CHECK(r.tools.OnVoiceText("activa los subtítulos") && r.tools.subtitles_enabled() && r.saved.back() == "tools_subs=1", "voice turns them on");
        r.tools.ShowSubtitle("Hola, ¿cómo estás? Mañana habrá sol");
        auto dbg = r.tools.Debug();
        CHECK(dbg.subtitle_visible && std::strcmp(dbg.subtitle_text, "Hola, como estas? Manana habra sol") == 0, "accents folded without a font: '%s'", dbg.subtitle_text);
        r.Run(2000);
        CHECK(r.tools.Debug().subtitle_visible, "still there");
        r.Run(5000);
        CHECK(!r.tools.Debug().subtitle_visible, "fades away");
        std::string longtext;
        for (int i = 0; i < 60; ++i) longtext += "año ";
        r.tools.ShowSubtitle(longtext.c_str());
        CHECK(ValidUtf8(r.tools.Debug().subtitle_text), "long text cut on a character boundary");
        CHECK(r.tools.OnVoiceText("quita los subtítulos") && !r.tools.subtitles_enabled(), "voice turns them off");
        r.Run(1500);
        CHECK(!r.tools.Debug().subtitle_visible, "hidden when switched off");
        r.tools.Stop();
        Rig a;
        a.accents = true;
        a.Start();
        a.tools.SetSubtitlesEnabled(true);
        a.tools.ShowSubtitle("¿Qué tal, señor?");
        CHECK(std::strcmp(a.tools.Debug().subtitle_text, "¿Qué tal, señor?") == 0, "accents kept with a font that has them");
        a.tools.Stop();
    }

    std::printf("== voice that must pass through\n");
    {
        Rig r;
        r.Start();
        CHECK(!r.tools.OnVoiceText("qué hora es") && !r.tools.OnVoiceText("qué tiempo hace") && !r.tools.OnVoiceText("") && !r.tools.OnVoiceText(nullptr), "not ours");
        r.clips_exist = false;
        CHECK(!r.tools.OnVoiceText("pon el nivel"), "without the sound the server still answers");
        CHECK(r.tools.tool() == ChipoTools::Tool::Level, "but the level opened");
        r.tools.Stop();
        r.tools.Stop();  // twice is fine
    }

    std::printf("== lv_timer_create fails\n");
    {
        const uint32_t children = lv_obj_get_child_count(lv_screen_active());
        const int timers = CountTimers();
        Rig r;
        g_fail_timer = true;
        const bool started = r.Start();
        g_fail_timer = false;
        CHECK(!started, "Start must report the failure");
        CHECK(lv_obj_get_child_count(lv_screen_active()) == children, "everything Build() made must be removed (%u -> %u)",
              children, lv_obj_get_child_count(lv_screen_active()));
        CHECK(CountTimers() == timers, "no timer left behind (%d -> %d)", timers, CountTimers());
        CHECK(!r.tools.OnVoiceText("pon el nivel") && r.tools.tool() == ChipoTools::Tool::None,
              "a module that did not start must ignore voice");
        r.Run(30000);
        CHECK(r.prefetches == 0 && r.clips.empty() && r.notes.empty(), "no hook may fire (prefetches=%d)", r.prefetches);
        r.tools.Stop();  // harmless on a module that did not start

        // Retrying later works like a first start.
        CHECK(r.Start(), "second Start must succeed once timers work");
        CHECK(CountTimers() == timers + 1, "the tick timer exists after the retry (%d -> %d)", timers, CountTimers());
        CHECK(r.tools.OnVoiceText("pon el nivel") && r.tools.tool() == ChipoTools::Tool::Level, "works after the retry");
        r.Run(30000);
        CHECK(r.prefetches == 1, "the tick runs after the retry (%d)", r.prefetches);
        r.tools.Stop();
        CHECK(lv_obj_get_child_count(lv_screen_active()) == children, "Stop leaves nothing behind");
        CHECK(CountTimers() == timers, "Stop leaves no timer");
    }

    if (g_failures == 0) std::printf("ALL TOOLS TESTS PASSED\n");
    return g_failures == 0 ? 0 : 1;
}
