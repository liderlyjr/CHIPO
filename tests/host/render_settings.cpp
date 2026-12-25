// Developer tool (not a test): renders the CHIPO SETTINGS menu and battery indicator to PPM. Usage: render_settings <out_dir>
#include <cstdio>
#include <string>
#include <vector>

#include "chipo_buddy_view.h"
#include "chipo_fonts.h"
#include "chipo_settings.h"

static uint32_t g_now = 1000;
static int g_level = 82;
static bool g_charging = true;
static ChipoBatteryIcon::Place g_place;
static uint32_t FakeTick() { return g_now; }
static std::vector<uint8_t> g_fb(480 * 480 * 2);
static void Flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
    const int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; ++y)
        for (int x = a->x1; x <= a->x2; ++x) {
            const uint8_t* s = px + ((y - a->y1) * w + (x - a->x1)) * 2;
            g_fb[(y * 480 + x) * 2] = s[0];
            g_fb[(y * 480 + x) * 2 + 1] = s[1];
        }
    lv_display_flush_ready(d);
}
static void Save(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n480 480\n255\n");
    for (int i = 0; i < 480 * 480; ++i) {
        const uint16_t v = g_fb[i * 2] | (g_fb[i * 2 + 1] << 8);
        const uint8_t rgb[3] = {static_cast<uint8_t>(((v >> 11) & 31) * 255 / 31), static_cast<uint8_t>(((v >> 5) & 63) * 255 / 63), static_cast<uint8_t>((v & 31) * 255 / 31)};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}
int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    lv_init();
    lv_tick_set_cb(FakeTick);
    static std::vector<uint8_t> buf(480 * 480 * 2);
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, buf.data(), nullptr, buf.size(), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, Flush);
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), 0);
    ChipoBuddyView clock;
    clock.Create(lv_screen_active(), &chipo_font_36);
    ChipoSettings s;
    using Where = ChipoBatteryIcon::Place::Where;
    ChipoSettings::Hooks h;
    h.get_volume = [] { return 70; };
    h.get_brightness = [] { return 80; };
    h.battery = [](int* l, bool* c, bool* dch) { *l = g_level; *c = g_charging; *dch = !g_charging; return true; };
    h.wifi = [](WifiView* w) { w->connected = true; w->ssid = "MiCasa"; w->rssi_dbm = -55; return true; };
    h.indicator_place = [] { return g_place; };
    h.clock = [] { return g_now; };
    s.Start(lv_screen_active(), std::move(h), "0.6.0");
    g_now += 6000; s.Step(g_now); lv_refr_now(nullptr); Save(out + "/settings_indicator.ppm");
    auto shot = [&](const char* name) {
        for (int i = 0; i < 40; ++i) { g_now += 150; lv_timer_handler(); }
        g_now = g_now / 2000 * 2000 + 2000; s.Step(g_now); lv_refr_now(nullptr); Save(out + "/" + name + ".ppm");
    };
    BuddyScreen c; c.color = 0x9FE8FF; c.digits[0] = '2'; c.digits[1] = '4'; c.digits[2] = '3'; c.digits[3] = '2';
    g_level = 12;
    clock.SetRotation(1); g_place.where = Where::Clock; g_place.rotation = 1; clock.Show(c); shot("bat_turned");
    clock.SetRotation(2); g_place.rotation = 2; g_level = 64; shot("bat_turned2");
    clock.SetRotation(0); g_place.rotation = 0; c.caption = "CONCENTRACIÓN 1/4"; c.progress = 16; clock.Show(c); shot("bat_upright");
    c = BuddyScreen{}; c.color = 0xC8641A; c.brightness = 100; c.footer = "Alarma 7:30 AM"; c.meridiem = 1; c.digits[0] = '1'; c.digits[1] = '1'; c.digits[2] = '0'; c.digits[3] = '5';
    g_place.brightness = 35; clock.Show(c); shot("bat_night");
    clock.Hide(); g_place = {}; g_charging = false; g_level = 12; shot("bat_low");
    g_level = 4; shot("bat_critical");
    s.Open(); lv_refr_now(nullptr); Save(out + "/settings_menu.ppm");
    return 0;
}
