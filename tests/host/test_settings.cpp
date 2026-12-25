// CHIPO SETTINGS on a real LVGL build: menu, battery, screen saver, burn-in shift, taps. Simulated time.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "chipo_settings.h"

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
static int CountIndevCallbacks() {
    int n = 0;
    for (lv_indev_t* in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in)) n += lv_indev_get_event_count(in);
    return n;
}

static uint32_t g_now = 1000;
static uint32_t FakeTick() { return g_now; }
static uint8_t g_buf[480 * 40 * 4];
static void Flush(lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); }

struct Rig {
    ChipoSettings s;
    int volume = 70, brightness = 80, applied_brightness = 80;
    int level = 60;
    bool charging = false, battery_ok = true, overlay = false, awake = false, restarted = false, wifi_config_requested = false;
    std::vector<std::string> notes, clips, emotions;
    std::vector<TapKind> reactions;
    int shifts = 0, sdx = 0, sdy = 0;
    int gazes = 0, lifts = 0;
    int clock_calls = 0;
    float gnx = 9, gny = 9;
    ChipoBatteryIcon::Place place;
    bool Start() {
        ChipoSettings::Hooks h;
        h.indicator_place = [this] { return place; };
        h.get_volume = [this] { return volume; };
        h.set_volume = [this](int v) { volume = v; };
        h.get_brightness = [this] { return brightness; };
        h.set_brightness = [this](int v, bool permanent) { applied_brightness = v; if (permanent) brightness = v; };
        h.battery = [this](int* l, bool* c, bool* d) { *l = level; *c = charging; *d = !charging; return battery_ok; };
        h.wifi = [](WifiView* w) { w->connected = true; w->ssid = "Casa"; w->rssi_dbm = -55; return true; };
        h.enter_wifi_config = [this] { wifi_config_requested = true; };
        h.restart = [this] { restarted = true; };
        h.notify = [this](const char* t) { notes.push_back(t); };
        h.play_clip = [this](const char* id) { clips.push_back(id); return true; };
        h.emotion = [this](const char* e, uint32_t) { emotions.push_back(e); };
        h.react = [this](TapKind k) { reactions.push_back(k); };
        h.gaze = [this](float nx, float ny, bool down) { if (down) { ++gazes; gnx = nx; gny = ny; } else ++lifts; };
        h.shift = [this](int dx, int dy) { ++shifts; sdx = dx; sdy = dy; };
        h.keep_awake = [this] { return awake; };
        h.overlay_active = [this] { return overlay; };
        h.clock = [this] { ++clock_calls; return g_now; };
        return s.Start(lv_screen_active(), std::move(h), "0.6.0");
    }
    void Run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 1000) { g_now += 1000; s.Step(g_now); } lv_timer_handler(); }
};

int main() {
    lv_init();
    lv_tick_set_cb(FakeTick);
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_buffers(d, g_buf, nullptr, sizeof(g_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, Flush);

    std::printf("== menu\n");
    {
        Rig r; CHECK(r.Start(), "start");
        CHECK(!r.s.open(), "closed at first");
        r.s.OnLongPress();
        CHECK(r.s.open(), "long press opens it");
        lv_timer_handler();
        r.s.Press(ChipoSettings::kVolUp);
        CHECK(r.volume == 80 && r.s.Debug().volume == 80, "volume +10 (%d)", r.volume);
        CHECK(!r.clips.empty() && r.clips.back() == "buddy_chime", "a chime lets you hear the new level");
        for (int i = 0; i < 5; ++i) r.s.Press(ChipoSettings::kVolUp);
        CHECK(r.volume == 100, "volume capped at 100");
        for (int i = 0; i < 12; ++i) r.s.Press(ChipoSettings::kVolDown);
        CHECK(r.volume == 0, "volume down to 0");
        for (int i = 0; i < 12; ++i) r.s.Press(ChipoSettings::kBriDown);
        CHECK(r.brightness == 5, "brightness never below 5 (%d)", r.brightness);
        r.s.Press(ChipoSettings::kBriUp);
        CHECK(r.brightness == 15, "brightness +10");
        r.s.SetLevel(true, 62);
        CHECK(r.volume == 70, "touching the volume bar sets it in steps of 10 (%d)", r.volume);
        r.s.SetLevel(false, -20);
        CHECK(r.brightness == 5, "dragging past the end keeps the screen visible (%d)", r.brightness);
        r.s.SetLevel(true, 0);
        r.s.Press(ChipoSettings::kRestart);
        CHECK(!r.restarted && r.s.Debug().restart_armed, "restart asks to be confirmed");
        r.Run(4000);
        CHECK(!r.s.Debug().restart_armed, "confirmation expires after 3 s");
        r.s.Press(ChipoSettings::kRestart);
        r.s.Press(ChipoSettings::kRestart);
        CHECK(r.restarted, "second tap restarts");
        r.s.Press(ChipoSettings::kClose);
        CHECK(!r.s.open(), "close");
        r.s.Press(ChipoSettings::kVolUp);
        CHECK(r.volume == 0, "buttons do nothing while closed");
        r.s.Open();
        r.Run(29000);
        CHECK(r.s.open(), "still open after 29 s");
        r.s.OnPressed();
        r.Run(29000);
        CHECK(r.s.open(), "a touch keeps it open");
        r.Run(2000);
        CHECK(!r.s.open(), "closes itself after 30 s without touches");
        r.overlay = true;
        r.s.OnLongPress();
        CHECK(!r.s.open(), "no menu over the weather, clock or games");
        r.overlay = false;
        r.s.Open();
        r.s.Press(ChipoSettings::kWifiConfig);
        CHECK(r.wifi_config_requested, "change Wi-Fi invokes the provisioning hook");
        CHECK(!r.s.open(), "Wi-Fi provisioning closes the settings menu first");
        r.s.Stop();
        r.s.Step(g_now);
    }

    std::printf("== weather taps and face taps\n");
    {
        Rig r; r.Start();
        CHECK(r.s.BlocksWeatherTap(200) && !r.s.BlocksWeatherTap(40) && !r.s.BlocksWeatherTap(420), "the face band is not for the weather");
        r.overlay = true;
        CHECK(r.s.BlocksWeatherTap(40), "nothing opens the weather over another screen");
        r.overlay = false;
        r.s.OnTap(180, 200);
        CHECK(r.reactions.size() == 1 && r.reactions[0] == TapKind::Poke, "tap on the face pokes it");
        r.s.OnTap(180, 400);
        CHECK(r.reactions.size() == 1, "taps outside the face band are ignored here");
        g_now += 300; r.s.OnTap(180, 200); g_now += 300; r.s.OnTap(180, 200);
        CHECK(r.reactions.size() == 3 && r.reactions.back() == TapKind::Tickle, "three quick taps tickle");
        CHECK(r.clips.back() == "murmur_2", "and it giggles");
        r.s.OnLongPress();
        CHECK(r.s.BlocksWeatherTap(40), "menu open blocks the weather");
        const size_t n = r.reactions.size();
        r.s.OnTap(180, 200);
        CHECK(r.reactions.size() == n, "no face reactions under the menu");
    }

    std::printf("== finger gaze\n");
    {
        Rig r; r.Start();
        r.s.OnTouchMove(480, 240);
        CHECK(r.gazes == 1 && r.gnx > 0.99f && std::fabs(r.gny) < 0.01f, "right edge: gaze (%.2f, %.2f)", r.gnx, r.gny);
        r.s.OnTouchMove(0, 0);
        CHECK(r.gnx < -0.99f && r.gny < -0.99f, "top left corner");
        r.s.OnTouchMove(9999, 9999);
        CHECK(r.gnx <= 1.0f && r.gny <= 1.0f, "clamped");
        r.s.OnTouchEnd();
        CHECK(r.lifts == 1, "finger lifted");
        r.overlay = true;
        const int n = r.gazes;
        r.s.OnTouchMove(100, 100);
        CHECK(r.gazes == n, "no gaze over other screens");
        r.overlay = false;
        r.s.OnLongPress();
        r.s.OnTouchMove(100, 100);
        CHECK(r.gazes == n, "no gaze under the menu");
    }

    std::printf("== battery\n");
    {
        Rig r; r.Start();
        r.Run(6000);
        CHECK(!r.s.Debug().indicator_visible && r.notes.empty(), "normal battery: out of the way");
        r.charging = true; r.level = 70;
        r.Run(6000);
        CHECK(r.s.Debug().indicator_visible && r.s.Debug().battery_state == BatteryState::Charging, "charging: indicator");
        r.charging = false; r.level = 16;
        r.Run(6000);
        CHECK(!r.s.Debug().indicator_visible && r.notes.empty(), "16 %% is not low yet");
        r.level = 15;
        r.Run(6000);
        CHECK(r.s.Debug().indicator_visible && r.s.Debug().battery_state == BatteryState::Low, "low: indicator");
        CHECK(r.notes.size() == 1 && r.notes[0] == "Batería baja: 15 %", "warning at 15 %% (%zu)", r.notes.size());
        r.level = 14; r.Run(6000);
        CHECK(r.notes.size() == 1, "once per threshold");
        r.level = 5; r.Run(6000);
        CHECK(r.notes.size() == 2 && r.s.Debug().battery_state == BatteryState::Critical, "warning at 5 %%");
        for (int i = 0; i < 4; ++i) r.Run(1000);  // blinking: must not crash
        r.battery_ok = false; r.Run(6000);
        CHECK(!r.s.Debug().indicator_visible && r.s.Debug().battery_state == BatteryState::Unknown, "no reading: no indicator, nothing invented");
    }

    std::printf("== battery indicator: blocks, and it turns with the clock\n");
    {
        using Where = ChipoBatteryIcon::Place::Where;
        Rig r; r.Start();
        r.charging = true; r.level = 12;
        r.Run(6000);
        auto i = r.s.Debug().indicator;
        CHECK(i.shown && i.blocks == 0 && i.w > i.h && i.x + i.w == 450 && i.y == 25, "upright, top right (%d,%d %dx%d)", i.x, i.y, i.w, i.h);
        const int length = i.w, thick = i.h;
        const bool was = i.blink_on;
        r.Run(1000);
        CHECK(r.s.Debug().indicator.blink_on != was, "charging: the next block blinks");
        r.place.where = Where::Clock; r.place.rotation = 1;
        r.Run(1000);
        i = r.s.Debug().indicator;
        CHECK(i.w == thick && i.h == length && i.x == 480 - 88 - thick && i.y == (480 - length) / 2, "turned right, centred over the digits (%d,%d)", i.x, i.y);
        r.place.rotation = 2;
        r.Run(1000);
        i = r.s.Debug().indicator;
        CHECK(i.w == thick && i.h == length && i.x == 88 && i.y == (480 - length) / 2, "turned left (%d,%d)", i.x, i.y);
        r.place = {}; r.place.where = Where::UnderFace;
        r.Run(1000);
        i = r.s.Debug().indicator;
        CHECK(i.w == length && i.x == (480 - length) / 2 && i.y == 368, "hat on: under the face (%d,%d)", i.x, i.y);
        r.place.hidden = true;
        r.Run(1000);
        CHECK(!r.s.Debug().indicator.shown, "out of the way of the subtitles");
        r.place = {};
        for (int level : {0, 7, 25, 50, 99}) {
            r.level = level; r.Run(6000);
            i = r.s.Debug().indicator;
            CHECK(i.shown && i.blocks == level / 25 && i.x + i.w == 450, "%d %%: %d blocks, right edge %d", level, i.blocks, i.x + i.w);
        }
        r.charging = false; r.level = 10; r.Run(6000);
        CHECK(r.s.Debug().indicator.blocks == 1, "low: one block left");
    }

    std::printf("== tired face on low battery\n");
    {
        Rig r; r.Start();
        r.level = 60; r.Run(6000);
        CHECK(r.emotions.empty(), "normal battery: never tired");
        r.level = 15; r.Run(6000);
        CHECK(r.emotions.size() == 1 && r.emotions[0] == "tired", "low: tired once (%zu)", r.emotions.size());
        r.Run(60000);
        CHECK(r.emotions.size() == 1, "not again before 2 min");
        r.Run(70000);
        CHECK(r.emotions.size() == 2, "again after 2 min");
        r.awake = true; r.Run(130000);
        CHECK(r.emotions.size() == 2, "not while something is going on");
        r.awake = false; r.charging = true; r.level = 10; r.Run(130000);
        CHECK(r.emotions.size() == 2, "never while charging");
        r.charging = false; r.level = 5; r.Run(6000);
        CHECK(r.emotions.size() == 3, "critical: right away");
        r.battery_ok = false; r.Run(130000);
        CHECK(r.emotions.size() == 3, "no reading: nothing invented");
    }

    std::printf("== screen saver and burn-in shift\n");
    {
        Rig r; r.Start();
        r.Run(60000);
        CHECK(!r.s.Debug().dimmed && r.applied_brightness == 80, "awake for the first minute");
        r.Run(1760000);
        CHECK(r.s.Debug().dimmed && r.applied_brightness == 32, "dim to 40 %% after half an hour (%d)", r.applied_brightness);
        r.Run(210000);
        CHECK(r.applied_brightness == 32, "and it stays readable (%d)", r.applied_brightness);
        r.s.NotifyActivity();
        CHECK(!r.s.Debug().dimmed && r.applied_brightness == 80, "a touch restores the user's level (%d)", r.applied_brightness);
        r.Run(1810000);
        CHECK(r.s.Debug().dimmed, "dims again");
        r.awake = true;
        r.Run(5000);
        CHECK(!r.s.Debug().dimmed && r.applied_brightness == 80, "never dimmed while something is happening");
        r.awake = false;
        r.Run(60000);
        CHECK(!r.s.Debug().dimmed, "the idle clock restarted");
        CHECK(r.shifts > 0 && r.sdx >= -3 && r.sdx <= 3 && r.sdy >= -3 && r.sdy <= 3, "the face drifted (%d changes)", r.shifts);
        r.Run(1810000);
        r.s.Open();
        CHECK(r.applied_brightness == 80 || !r.s.Debug().dimmed, "opening the menu wakes the screen");
        r.Run(60000);
        CHECK(!r.s.Debug().dimmed || !r.s.open(), "no dimming while the menu is open");
        r.s.Stop();
    }

    std::printf("== lv_timer_create fails\n");
    {
        const uint32_t children = lv_obj_get_child_count(lv_screen_active());
        const int timers = CountTimers();
        const int callbacks = CountIndevCallbacks();
        Rig r;
        g_fail_timer = true;
        const bool started = r.Start();
        g_fail_timer = false;
        CHECK(!started, "Start must report the failure");
        CHECK(lv_obj_get_child_count(lv_screen_active()) == children, "menu and indicator must be removed (%u -> %u)",
              children, lv_obj_get_child_count(lv_screen_active()));
        CHECK(CountTimers() == timers, "no timer left behind (%d -> %d)", timers, CountTimers());
        CHECK(CountIndevCallbacks() == callbacks, "no input callback registered (%d -> %d)", callbacks, CountIndevCallbacks());
        CHECK(!r.s.open(), "closed");
        r.s.OnLongPress();  // a module that did not start must ignore input
        CHECK(!r.s.open(), "long press must not open a menu that was never built");
        r.Run(5000);
        CHECK(r.shifts == 0 && r.notes.empty() && r.clips.empty() && r.emotions.empty(), "no hook may fire (shifts=%d)", r.shifts);
        r.s.Stop();  // harmless on a module that did not start

        // Retrying later works like a first start.
        CHECK(r.Start(), "second Start must succeed once timers work");
        CHECK(lv_obj_get_child_count(lv_screen_active()) > children, "menu built on the retry");
        r.s.OnLongPress();
        CHECK(r.s.open(), "long press opens the menu after the retry");
        r.s.Close();
        CHECK(CountTimers() == timers + 1, "the tick timer exists after the retry (%d -> %d)", timers, CountTimers());
        const int clock_before = r.clock_calls;
        for (int i = 0; i < 20; ++i) {  // driven by LVGL's own timer, not by calling Step() by hand
            g_now += 1000;
            lv_timer_handler();
        }
        CHECK(r.clock_calls > clock_before, "the 1 s tick runs after the retry (%d calls)", r.clock_calls - clock_before);
        r.s.Stop();
        CHECK(lv_obj_get_child_count(lv_screen_active()) == children, "Stop leaves nothing behind");
        CHECK(CountTimers() == timers && CountIndevCallbacks() == callbacks, "Stop leaves no timer or callback");
    }

    if (g_failures == 0) std::printf("ALL SETTINGS TESTS PASSED\n");
    return g_failures == 0 ? 0 : 1;
}
