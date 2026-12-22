#include "chipo_settings.h"

#include "chipo_fonts.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint32_t kTickMs = 1000;
constexpr uint32_t kMenuIdleCloseMs = 30000;
constexpr uint32_t kBatteryEveryMs = 5000;
constexpr uint32_t kRestartArmMs = 3000;
constexpr uint32_t kCyan = 0xC9A6FF;   // CHIPO lilac (the name stays: it is the main accent)
constexpr uint32_t kPink = 0xFF6FB5;   // soft pink, second accent
constexpr uint32_t kGreen = 0x39FF88;
constexpr uint32_t kAmber = 0xFFB000;
constexpr uint32_t kRed = 0xFF3B30;
constexpr uint32_t kTile = 0x1B1526, kTilePressed = 0x3A2C55;  // the surfaces of the CHIPO panels
constexpr int kBlockRadius = 7;
constexpr int kBarBlocks = 10;

lv_obj_t* Box(lv_obj_t* parent, int x, int y, int w, int h, int radius, uint32_t color, int opa = 255) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, static_cast<lv_opa_t>(opa), 0);
    lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return o;
}

lv_obj_t* Text(lv_obj_t* parent, const lv_font_t* font, int x, int y, int w, uint32_t color, lv_text_align_t align) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, 36);
    return l;
}

// A solid block button; returns it, the label is its first child.
lv_obj_t* Button(lv_obj_t* parent, const lv_font_t* font, int x, int y, int w, int h, const char* text, uint32_t color) {
    lv_obj_t* b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, kBlockRadius, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(kTile), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(kTilePressed), LV_STATE_PRESSED);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_center(l);
    return b;
}

// Ten blocks; the lit ones are the level. Touch or drag it to set the level.
lv_obj_t* Bar(lv_obj_t* parent, int x, int y, int w, int h) {
    lv_obj_t* b = Box(parent, x, y, w, h, 0, 0x000000, 0);
    const int step = w / kBarBlocks;
    for (int i = 0; i < kBarBlocks; ++i) Box(b, i * step + 3, 0, step - 6, h, 4, kTile);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_set_ext_click_area(b, 8);
    return b;
}

void SetBar(lv_obj_t* bar, int percent, uint32_t rgb) {
    const int lit = (percent + 5) / kBarBlocks;
    for (int i = 0; i < kBarBlocks; ++i) {
        const lv_color_t c = lv_color_hex(i < lit || (i == 0 && percent > 0) ? rgb : kTile);
        lv_obj_t* o = lv_obj_get_child(bar, i);
        if (!lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
    }
}

void SetText(lv_obj_t* label, const char* text) {
    if (label && std::strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}
}  // namespace

ChipoSettings::ChipoSettings() = default;
ChipoSettings::~ChipoSettings() { Stop(); }

uint32_t ChipoSettings::Now() const { return hooks_.clock ? hooks_.clock() : lv_tick_get(); }

bool ChipoSettings::Start(lv_obj_t* parent, Hooks hooks, const char* version, const lv_font_t* font) {
    if (running_) return true;
    if (!parent) return false;
    hooks_ = std::move(hooks);
    if (!font) font = &chipo_font_36;
    int32_t w = lv_obj_get_width(parent), h = lv_obj_get_height(parent);
    if (w <= 0) w = 480;
    if (h <= 0) h = 480;
    (void)w; (void)h;
    Build(font, version ? version : "");
    if (!menu_ || !indicator_) {
        Stop();
        return false;
    }
    timer_ = lv_timer_create(TimerCallback, kTickMs, this);
    if (timer_ == nullptr) {
        // Without the tick the battery check, the screen saver and the idle handling would never run.
        // Nothing is registered on the input devices yet: remove the menu and the indicator and drop the
        // hooks, so Start() can be called again later.
        Stop();
        hooks_ = Hooks{};
        return false;
    }
    for (lv_indev_t* in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in)) {
        if (lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER) {
            lv_indev_add_event_cb(in, IndevCallback, LV_EVENT_PRESSED, this);
            lv_indev_add_event_cb(in, IndevCallback, LV_EVENT_LONG_PRESSED, this);
            lv_indev_add_event_cb(in, IndevCallback, LV_EVENT_CLICKED, this);
            lv_indev_add_event_cb(in, IndevCallback, LV_EVENT_PRESSING, this);
            lv_indev_add_event_cb(in, IndevCallback, LV_EVENT_RELEASED, this);
        }
    }
    start_ms_ = last_activity_ms_ = last_battery_ms_ = Now();
    if (hooks_.get_volume) volume_ = hooks_.get_volume();
    if (hooks_.get_brightness) user_brightness_ = brightness_ = hooks_.get_brightness();
    running_ = true;
    return true;
}

void ChipoSettings::Stop() {
    if (running_) {
        for (lv_indev_t* in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in)) {
            lv_indev_remove_event_cb_with_user_data(in, IndevCallback, this);
        }
    }
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    if (dimmed_ && hooks_.set_brightness) hooks_.set_brightness(user_brightness_, false);
    dimmed_ = false;
    if (menu_) lv_obj_delete(menu_);
    if (indicator_) lv_obj_delete(indicator_);
    menu_ = bar_vol_ = bar_bri_ = val_vol_ = val_bri_ = info_bat_ = info_wifi_ = info_ver_ = restart_label_ = nullptr;
    indicator_ = indicator_fill_ = indicator_text_ = nullptr;
    open_ = false;
    running_ = false;
}

void ChipoSettings::Build(const lv_font_t* font, const char* version) {
    // The menu layout is in design pixels (368 x 448); on the 480 x 480 screen it is centred in
    // a full-screen black menu_, so nothing else shows through and the content stays clear of the corners.
    constexpr int kLayoutW = 368, kLayoutH = 448;
    int w = static_cast<int>(lv_display_get_horizontal_resolution(nullptr));
    int h = static_cast<int>(lv_display_get_vertical_resolution(nullptr));
    if (w <= 0) w = kLayoutW;
    if (h <= 0) h = kLayoutH;
    // ---- battery indicator (top-right side, only while charging or low) -----------------------
    // Keep the centre clear for the clock and XiaoZhi/CHIPO status overlays.
    indicator_ = Box(lv_screen_active(), std::max(8, w - 128), 14, 104, 36, 0, 0x000000, 0);
    lv_obj_t* cell = Box(indicator_, 72, 7, 28, 18, 4, 0x000000, 0);  // a little battery made of blocks
    lv_obj_set_style_border_width(cell, 3, 0);
    lv_obj_set_style_border_color(cell, lv_color_hex(kGreen), 0);
    Box(indicator_, 101, 12, 3, 8, 0, kGreen);
    indicator_fill_ = Box(cell, 5, 5, 4, 8, 0, kGreen);
    indicator_text_ = Text(indicator_, font, 0, 0, 66, kGreen, LV_TEXT_ALIGN_RIGHT);
    lv_obj_add_flag(indicator_, LV_OBJ_FLAG_HIDDEN);

    // ---- menu ---------------------------------------------------------------------------------
    menu_ = Box(lv_screen_active(), 0, 0, w, h, 0, 0x000000);
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_CLICKABLE);  // swallows the taps: nothing under the menu reacts
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_HIDDEN);
    // Two level rows, three lines of facts and three buttons, on one 440-wide column centred on the screen.
    const int cw = std::min(std::max(w, kLayoutW), 440);
    const int ox = (w - cw) / 2;
    const int oy = h > kLayoutH ? (h - kLayoutH) / 2 : 0;
    const int m = 10, sq = 56, bar_x = m + sq + 12, bar_w = (cw - 2 * bar_x) / kBarBlocks * kBarBlocks, plus_x = cw - m - sq;
    const int third = (cw - 2 * m - 24) / 3;
    lv_obj_t* content = Box(menu_, ox, oy, cw, kLayoutH, 0, 0x000000, 0);
    lv_obj_t* title = Text(content, font, 0, 0, cw, 0xE2C8FF, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(title, "Ajustes");

    lv_obj_t* l_vol = Text(content, font, m, 44, 200, 0xFFFFFF, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(l_vol, "Volumen");
    val_vol_ = Text(content, font, cw - m - 140, 44, 140, kCyan, LV_TEXT_ALIGN_RIGHT);
    lv_obj_t* b0 = Button(content, font, m, 84, sq, sq, "-", kCyan);
    bar_vol_ = Bar(content, bar_x, 94, bar_w, 36);
    lv_obj_t* b1 = Button(content, font, plus_x, 84, sq, sq, "+", kCyan);

    lv_obj_t* l_bri = Text(content, font, m, 154, 200, 0xFFFFFF, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(l_bri, "Brillo");
    val_bri_ = Text(content, font, cw - m - 140, 154, 140, kPink, LV_TEXT_ALIGN_RIGHT);
    lv_obj_t* b2 = Button(content, font, m, 194, sq, sq, "-", kPink);
    bar_bri_ = Bar(content, bar_x, 204, bar_w, 36);
    lv_obj_t* b3 = Button(content, font, plus_x, 194, sq, sq, "+", kPink);
    for (lv_obj_t* bar : {bar_vol_, bar_bri_}) {
        lv_obj_add_event_cb(bar, BarCallback, LV_EVENT_PRESSED, this);
        lv_obj_add_event_cb(bar, BarCallback, LV_EVENT_PRESSING, this);
        lv_obj_add_event_cb(bar, BarCallback, LV_EVENT_RELEASED, this);
    }

    info_bat_ = Text(content, font, m, 266, cw - 2 * m, kGreen, LV_TEXT_ALIGN_LEFT);
    info_wifi_ = Text(content, font, m, 302, cw - 2 * m, 0xE2C8FF, LV_TEXT_ALIGN_LEFT);
    info_ver_ = Text(content, font, m, 338, cw - 2 * m, 0x9A86BE, LV_TEXT_ALIGN_LEFT);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "CHIPO OS %s", version);
    lv_label_set_text(info_ver_, buf);

    lv_obj_t* b6 = Button(content, font, m, 386, third, 58, "Wi-Fi", 0xE2C8FF);
    lv_obj_t* b4 = Button(content, font, m + third + 12, 386, third, 58, "Reiniciar", kPink);
    restart_label_ = lv_obj_get_child(b4, 0);
    lv_obj_t* b5 = Button(content, font, m + 2 * (third + 12), 386, third, 58, "Cerrar", 0xFFFFFF);

    lv_obj_t* buttons[kActionCount] = {b0, b1, b2, b3, b4, b5, b6};
    for (int i = 0; i < kActionCount; ++i) {
        btn_[i] = Btn{this, i};
        lv_obj_add_event_cb(buttons[i], ButtonCallback, LV_EVENT_CLICKED, &btn_[i]);
    }
}

void ChipoSettings::Refresh() {
    if (!menu_) return;
    char buf[48];
    SetBar(bar_vol_, volume_, kCyan);
    std::snprintf(buf, sizeof(buf), "%d %%", volume_);
    SetText(val_vol_, buf);
    SetBar(bar_bri_, brightness_, kPink);
    std::snprintf(buf, sizeof(buf), "%d %%", brightness_);
    SetText(val_bri_, buf);
    SetText(info_bat_, (std::string("Batería  ") + battery_.text).c_str());
    WifiView wv;
    if (hooks_.wifi) hooks_.wifi(&wv);
    SetText(info_wifi_, ("Wi-Fi  " + WifiText(wv)).c_str());
}

void ChipoSettings::Open() {
    if (!running_ || open_) return;
    const bool was_dimmed = dimmed_;
    NotifyActivity();  // wakes the screen first
    if (hooks_.get_volume) volume_ = hooks_.get_volume();
    // While the saver was on, the backlight reads the dimmed level (or a value in transition): use the user's own.
    if (!was_dimmed && hooks_.get_brightness) user_brightness_ = hooks_.get_brightness();
    brightness_ = user_brightness_;
    open_ = true;
    opened_ms_ = Now();
    restart_armed_until_ms_ = 0;
    lv_label_set_text(restart_label_, "Reiniciar");
    last_battery_ms_ = Now() - kBatteryEveryMs;  // read the battery right now
    UpdateBattery(Now());
    Refresh();
    lv_obj_remove_flag(menu_, LV_OBJ_FLAG_HIDDEN);
}

void ChipoSettings::Close() {
    if (!running_ || !open_) return;
    open_ = false;
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_HIDDEN);
}

void ChipoSettings::NotifyActivity() {
    last_activity_ms_ = Now();
    if (dimmed_) {
        dimmed_ = false;
        dim_percent_ = 100;
        if (hooks_.set_brightness) hooks_.set_brightness(user_brightness_, false);
    }
}

void ChipoSettings::OnPressed() {
    NotifyActivity();
    if (open_) opened_ms_ = Now();  // touching the menu keeps it open
}

void ChipoSettings::OnLongPress() {
    if (!running_ || open_) return;
    if (hooks_.overlay_active && hooks_.overlay_active()) return;
    Open();
}

bool ChipoSettings::BlocksWeatherTap(int y) const {
    if (open_) return true;
    if (hooks_.overlay_active && hooks_.overlay_active()) return true;
    return InFaceBand(y);
}

void ChipoSettings::OnTap(int x, int y) {
    (void)x;
    if (!running_ || open_) return;
    if (hooks_.overlay_active && hooks_.overlay_active()) return;
    if (!InFaceBand(y)) return;
    const TapKind kind = taps_.OnTap(Now());
    if (kind == TapKind::Tickle && hooks_.play_clip) hooks_.play_clip("murmur_2");  // a giggle
    if (hooks_.react) hooks_.react(kind);
}

void ChipoSettings::OnTouchMove(int x, int y) {
    if (!running_ || open_ || !hooks_.gaze) return;
    if (hooks_.overlay_active && hooks_.overlay_active()) return;
    int32_t w = lv_display_get_horizontal_resolution(nullptr);
    int32_t h = lv_display_get_vertical_resolution(nullptr);
    if (w <= 0) w = 480;
    if (h <= 0) h = 480;
    float nx = (static_cast<float>(x) - static_cast<float>(w) / 2.0f) / (static_cast<float>(w) / 2.0f);
    float ny = (static_cast<float>(y) - static_cast<float>(h) / 2.0f) / (static_cast<float>(h) / 2.0f);
    hooks_.gaze(nx < -1 ? -1 : (nx > 1 ? 1 : nx), ny < -1 ? -1 : (ny > 1 ? 1 : ny), true);
}

void ChipoSettings::OnTouchEnd() {
    if (running_ && hooks_.gaze) hooks_.gaze(0, 0, false);
}

void ChipoSettings::Press(int action) {
    if (!running_ || !open_) return;
    opened_ms_ = Now();
    switch (action) {
    case kVolDown:
    case kVolUp:
        volume_ = SettingsStep(volume_, action == kVolUp ? 1 : -1, 0, 100);
        if (hooks_.set_volume) hooks_.set_volume(volume_);
        if (hooks_.play_clip) hooks_.play_clip("buddy_chime");  // so the new level can be heard
        break;
    case kBriDown:
    case kBriUp:
        brightness_ = SettingsStep(brightness_, action == kBriUp ? 1 : -1, 5, 100);
        user_brightness_ = brightness_;
        if (hooks_.set_brightness) hooks_.set_brightness(brightness_, true);
        break;
    case kRestart:
        if (Now() < restart_armed_until_ms_) {
            if (hooks_.restart) hooks_.restart();
        } else {
            restart_armed_until_ms_ = Now() + kRestartArmMs;
            lv_label_set_text(restart_label_, "¿Seguro?");
        }
        break;
    case kClose:
        Close();
        break;
    case kWifiConfig:
        Close();
        if (hooks_.enter_wifi_config) hooks_.enter_wifi_config();
        return;  // provisioning changes device state; do not refresh the menu
    default:
        break;
    }
    Refresh();
}

void ChipoSettings::UpdateBattery(uint32_t now_ms) {
    if (now_ms - last_battery_ms_ < kBatteryEveryMs) return;
    last_battery_ms_ = now_ms;
    int level = -1;
    bool charging = false, discharging = false;
    const bool ok = hooks_.battery && hooks_.battery(&level, &charging, &discharging);
    battery_ = ClassifyBattery(ok, level, charging, discharging);
    int threshold = 0;
    if (BatteryCrossedWarning(last_level_, battery_.percent, &threshold) && !charging) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Batería baja: %d %%", threshold);
        if (hooks_.notify) hooks_.notify(buf);
        if (hooks_.play_clip) hooks_.play_clip("buddy_timer_done");
    }
    last_level_ = battery_.percent;
    // Low battery: now and then the face looks tired (only when nothing else is going on; never while charging).
    const uint32_t tired_every = TiredFaceIntervalMs(battery_.state);
    if (tired_every == 0 || charging) {
        tired_seen_ = false;
    } else if (hooks_.emotion && !(hooks_.keep_awake && hooks_.keep_awake()) &&
               (!tired_seen_ || now_ms - last_tired_ms_ >= tired_every)) {
        tired_seen_ = true;
        last_tired_ms_ = now_ms;
        hooks_.emotion("tired", 7000);
    }
    const bool show = BatteryIndicatorVisible(battery_);
    if (show != indicator_visible_) {
        indicator_visible_ = show;
        if (show) lv_obj_remove_flag(indicator_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(indicator_, LV_OBJ_FLAG_HIDDEN);
    }
    if (show) {
        const uint32_t color = battery_.state == BatteryState::Charging ? kGreen
                             : battery_.state == BatteryState::Critical ? kRed : kAmber;
        const lv_color_t c = lv_color_hex(color);
        if (!lv_color_eq(lv_obj_get_style_bg_color(indicator_fill_, LV_PART_MAIN), c)) {
            lv_obj_set_style_bg_color(indicator_fill_, c, 0);
            lv_obj_set_style_text_color(indicator_text_, c, 0);
            lv_obj_set_style_border_color(lv_obj_get_parent(indicator_fill_), c, 0);
            lv_obj_set_style_bg_color(lv_obj_get_child(indicator_, 1), c, 0);
        }
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", battery_.percent);
        SetText(indicator_text_, buf);
        lv_obj_set_width(indicator_fill_, std::max(3, (battery_.percent * 18) / 100));
    }
    if (open_) Refresh();
}

void ChipoSettings::ApplyBrightness(int user_percent, int dim_percent) {
    if (!hooks_.set_brightness) return;
    hooks_.set_brightness(std::max(3, user_percent * dim_percent / 100), false);
}

void ChipoSettings::UpdateSaver(uint32_t now_ms) {
    if (hooks_.keep_awake && hooks_.keep_awake()) {
        last_activity_ms_ = now_ms;  // something is going on: the idle clock restarts
        if (dimmed_) NotifyActivity();
        return;
    }
    if (open_) return;
    const int target = DimPercent(now_ms - last_activity_ms_);
    if (target < 100) {
        if (!dimmed_) {
            if (hooks_.get_brightness) user_brightness_ = hooks_.get_brightness();
            dimmed_ = true;
        }
        if (target != dim_percent_) {
            dim_percent_ = target;
            ApplyBrightness(user_brightness_, target);
        }
    }
}

void ChipoSettings::Step(uint32_t now_ms) {
    if (!running_) return;
    UpdateBattery(now_ms);
    UpdateSaver(now_ms);
    if (open_ && now_ms - opened_ms_ >= kMenuIdleCloseMs) Close();
    if (restart_armed_until_ms_ != 0 && now_ms >= restart_armed_until_ms_ && open_) {
        restart_armed_until_ms_ = 0;
        lv_label_set_text(restart_label_, "Reiniciar");
    }
    if (indicator_visible_ && battery_.state == BatteryState::Critical) {  // blinks when nearly empty
        lv_obj_set_style_opa(indicator_, ((now_ms / 1000) % 2) ? LV_OPA_40 : LV_OPA_COVER, 0);
    } else if (indicator_ && lv_obj_get_style_opa(indicator_, LV_PART_MAIN) != LV_OPA_COVER) {
        lv_obj_set_style_opa(indicator_, LV_OPA_COVER, 0);
    }
    int dx = 0, dy = 0;
    PixelShift(now_ms - start_ms_, &dx, &dy);
    if (dx != shift_x_ || dy != shift_y_) {
        shift_x_ = dx;
        shift_y_ = dy;
        if (hooks_.shift) hooks_.shift(dx, dy);
    }
}

ChipoSettings::DebugInfo ChipoSettings::Debug() const {
    DebugInfo d{};
    d.open = open_;
    d.volume = volume_;
    d.brightness = brightness_;
    d.dimmed = dimmed_;
    d.dim_percent = dim_percent_;
    d.indicator_visible = indicator_visible_;
    d.battery_state = battery_.state;
    d.shift_x = shift_x_;
    d.shift_y = shift_y_;
    d.restart_armed = restart_armed_until_ms_ != 0;
    return d;
}

void ChipoSettings::TimerCallback(lv_timer_t* timer) {
    auto* self = static_cast<ChipoSettings*>(lv_timer_get_user_data(timer));
    if (self) self->Step(self->Now());
}

void ChipoSettings::IndevCallback(lv_event_t* e) {
    auto* self = static_cast<ChipoSettings*>(lv_event_get_user_data(e));
    if (!self) return;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED: self->OnPressed(); break;
    case LV_EVENT_LONG_PRESSED: self->OnLongPress(); break;
    case LV_EVENT_PRESSING: {
        lv_point_t p{0, 0};
        lv_indev_t* in = lv_event_get_indev(e);
        if (in) lv_indev_get_point(in, &p);
        self->OnTouchMove(p.x, p.y);
        break;
    }
    case LV_EVENT_RELEASED: self->OnTouchEnd(); break;
    case LV_EVENT_CLICKED: {
        lv_point_t p{0, 0};
        lv_indev_t* in = lv_event_get_indev(e);
        if (in) lv_indev_get_point(in, &p);
        self->OnTap(p.x, p.y);
        break;
    }
    default: break;
    }
}

// Touching or dragging a bar sets its level in steps of 10. The chime sounds once, when the finger leaves.
void ChipoSettings::BarCallback(lv_event_t* e) {
    auto* self = static_cast<ChipoSettings*>(lv_event_get_user_data(e));
    if (!self || !self->running_ || !self->open_) return;
    auto* bar = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    const bool volume = bar == self->bar_vol_;
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        if (volume && self->hooks_.play_clip) self->hooks_.play_clip("buddy_chime");
        return;
    }
    lv_point_t p{0, 0};
    lv_indev_t* in = lv_event_get_indev(e);
    if (!in) return;
    lv_indev_get_point(in, &p);
    lv_area_t a;
    lv_obj_get_coords(bar, &a);
    self->SetLevel(volume, static_cast<int>((p.x - a.x1) * 100 / std::max<int32_t>(1, a.x2 - a.x1 + 1)));
}

void ChipoSettings::SetLevel(bool volume, int percent) {
    if (!running_ || !open_) return;
    opened_ms_ = Now();
    int v = std::clamp((percent + 9) / 10 * 10, volume ? 0 : 5, 100);
    if (v == (volume ? volume_ : brightness_)) return;
    if (volume) {
        volume_ = v;
        if (hooks_.set_volume) hooks_.set_volume(v);
    } else {
        brightness_ = user_brightness_ = v;
        if (hooks_.set_brightness) hooks_.set_brightness(v, true);
    }
    Refresh();
}

void ChipoSettings::ButtonCallback(lv_event_t* e) {
    auto* b = static_cast<Btn*>(lv_event_get_user_data(e));
    if (b && b->self) b->self->Press(b->action);
}
