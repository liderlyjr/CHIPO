#include "chipo_battery_icon.h"

#include <algorithm>

namespace {
constexpr int kUnit = 4;                       // pixels per grid unit
constexpr int kBodyW = 15, kBodyH = 7;         // the battery, in units (the tip adds one)
constexpr int kBlocks = 4;
constexpr int kGapDigits = 3, kGapBolt = 2;
constexpr uint32_t kText = 0xE6DCF5;           // pale lilac: the number
constexpr uint32_t kGreen = 0x39FF88, kAmber = 0xFFB000, kRed = 0xFF3B30;

// 3 x 5 cells per digit, rows from the top, bit 2 = left cell.
constexpr uint8_t kDigit[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                                   {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
constexpr uint8_t kBolt[5] = {1, 2, 7, 2, 4};

uint32_t ColorOf(BatteryState s) {
    return s == BatteryState::Critical ? kRed : s == BatteryState::Low ? kAmber : kGreen;
}
lv_color_t Scaled(uint32_t rgb, int percent) {
    return lv_color_make(((rgb >> 16) & 255) * percent / 100, ((rgb >> 8) & 255) * percent / 100, (rgb & 255) * percent / 100);
}
int DigitCount(int v) { return v >= 100 ? 3 : v >= 10 ? 2 : 1; }
int SolidBlocks(int percent, BatteryState s) {
    // Charging: only whole quarters are solid, the next one blinks. Otherwise the quarter in use counts.
    const int n = s == BatteryState::Charging ? percent / 25 : (percent + 24) / 25;
    return std::clamp(n, 0, kBlocks);
}
}  // namespace

bool ChipoBatteryIcon::Create(lv_obj_t* parent, int screen_w, int screen_h) {
    if (obj_) return true;
    obj_ = lv_obj_create(parent);
    if (!obj_) return false;
    screen_w_ = screen_w;
    screen_h_ = screen_h;
    lv_obj_remove_style_all(obj_);
    lv_obj_remove_flag(obj_, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_add_flag(obj_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(obj_, DrawCallback, LV_EVENT_DRAW_MAIN, this);
    Layout();
    return true;
}

void ChipoBatteryIcon::Destroy() {
    if (obj_) lv_obj_delete(obj_);
    obj_ = nullptr;
    visible_ = false;
    blink_on_ = true;
    state_ = BatteryState::Unknown;
    place_ = Place{};
}

int ChipoBatteryIcon::Units() const {
    return kBodyW + 1 + kGapDigits + DigitCount(percent_) * 4 - 1 + (state_ == BatteryState::Charging ? kGapBolt + 3 : 0);
}

void ChipoBatteryIcon::Layout() {
    if (!obj_) return;
    const bool turned = place_.rotation != 0;
    const int w = Units() * kUnit, h = kBodyH * kUnit;
    const int lw = turned ? screen_h_ : screen_w_, lh = turned ? screen_w_ : screen_h_;
    int x = (lw - w) / 2, y = 0;
    switch (place_.where) {
    case Place::Where::Corner: x = lw - w - 30; y = 25; break;
    case Place::Where::Clock: y = turned ? 88 : 36; break;  // upright, the caption of the clock is below it
    case Place::Where::UnderFace: y = lh - 112; break;
    }
    if (place_.rotation == 1) {  // same turns as the clock
        lv_obj_set_pos(obj_, screen_w_ - y - h, x);
    } else if (place_.rotation == 2) {
        lv_obj_set_pos(obj_, y, screen_h_ - x - w);
    } else {
        lv_obj_set_pos(obj_, x, y);
    }
    lv_obj_set_size(obj_, turned ? h : w, turned ? w : h);
    const bool show = visible_ && !place_.hidden;
    if (show == lv_obj_has_flag(obj_, LV_OBJ_FLAG_HIDDEN)) {
        if (show) lv_obj_remove_flag(obj_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(obj_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(obj_);
}

void ChipoBatteryIcon::Set(const BatteryView& battery, bool visible) {
    const int percent = std::clamp(battery.percent, 0, 100);
    if (visible == visible_ && (!visible || (percent == percent_ && battery.state == state_))) return;
    visible_ = visible;
    if (visible) {
        percent_ = percent;
        state_ = battery.state;
        blink_on_ = true;
    }
    Layout();
}

void ChipoBatteryIcon::Move(const Place& p) {
    if (p.where == place_.where && p.rotation == place_.rotation && p.brightness == place_.brightness && p.hidden == place_.hidden) return;
    place_ = p;
    if (place_.rotation < 0 || place_.rotation > 2) place_.rotation = 0;
    Layout();
}

void ChipoBatteryIcon::Tick(uint32_t now_ms) {
    if (!obj_ || !visible_) return;
    const bool blinks = state_ == BatteryState::Charging || state_ == BatteryState::Critical;
    const bool on = !blinks || (now_ms / 1000) % 2 == 0;
    if (on == blink_on_) return;
    blink_on_ = on;
    lv_obj_invalidate(obj_);
}

void ChipoBatteryIcon::DrawCallback(lv_event_t* e) { static_cast<ChipoBatteryIcon*>(lv_event_get_user_data(e))->Draw(e); }

void ChipoBatteryIcon::Draw(lv_event_t* e) const {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t box;
    lv_obj_get_coords(obj_, &box);
    const int length = Units();
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    // Rectangle in grid units of the upright drawing, turned like the clock.
    auto fill = [&](int x, int y, int w, int h, lv_color_t color, int radius = 0) {
        int sx = x, sy = y, sw = w, sh = h;
        if (place_.rotation == 1) { sx = kBodyH - y - h; sy = x; sw = h; sh = w; }
        else if (place_.rotation == 2) { sx = y; sy = length - x - w; sw = h; sh = w; }
        lv_area_t a;
        a.x1 = box.x1 + sx * kUnit;
        a.y1 = box.y1 + sy * kUnit;
        a.x2 = a.x1 + sw * kUnit - 1;
        a.y2 = a.y1 + sh * kUnit - 1;
        dsc.bg_color = color;
        dsc.radius = radius;
        lv_draw_rect(layer, &dsc, &a);
    };
    auto glyph = [&](const uint8_t* rows, int x, lv_color_t color) {
        for (int r = 0; r < 5; ++r) {
            for (int c = 0; c < 3; ++c) {
                if (!((rows[r] >> (2 - c)) & 1)) continue;
                int n = 1;
                while (c + n < 3 && ((rows[r] >> (2 - c - n)) & 1)) ++n;  // neighbours in one rectangle
                fill(x + c, 1 + r, n, 1, color);
                c += n - 1;
            }
        }
    };
    const uint32_t rgb = ColorOf(state_);
    const lv_color_t color = Scaled(rgb, place_.brightness), faint = Scaled(rgb, place_.brightness / 6);
    // Case without its corner cells, tip and blocks.
    fill(1, 0, kBodyW - 2, 1, color);
    fill(1, kBodyH - 1, kBodyW - 2, 1, color);
    fill(0, 1, 1, kBodyH - 2, color);
    fill(kBodyW - 1, 1, 1, kBodyH - 2, color);
    fill(kBodyW, 2, 1, 3, color);
    const int solid = SolidBlocks(percent_, state_);
    for (int i = 0; i < kBlocks; ++i) {
        bool on = i < solid;
        if (state_ == BatteryState::Charging && i == solid) on = blink_on_;
        if (state_ == BatteryState::Critical && i < solid) on = blink_on_;
        fill(2 + i * 3, 2, 2, 3, on ? color : faint);
    }
    int x = kBodyW + 1 + kGapDigits;
    const lv_color_t text = Scaled(state_ == BatteryState::Critical ? kRed : kText, place_.brightness);
    for (int d = DigitCount(percent_), div = d == 3 ? 100 : d == 2 ? 10 : 1; div > 0; div /= 10, x += 4) {
        glyph(kDigit[(percent_ / div) % 10], x, text);
    }
    if (state_ == BatteryState::Charging) glyph(kBolt, x - 1 + kGapBolt, color);
}

ChipoBatteryIcon::DebugInfo ChipoBatteryIcon::Debug() const {
    DebugInfo d{};
    if (!obj_) return d;
    lv_obj_update_layout(obj_);
    d.shown = !lv_obj_has_flag(obj_, LV_OBJ_FLAG_HIDDEN);
    d.x = lv_obj_get_x(obj_);
    d.y = lv_obj_get_y(obj_);
    d.w = lv_obj_get_width(obj_);
    d.h = lv_obj_get_height(obj_);
    d.rotation = place_.rotation;
    d.blocks = SolidBlocks(percent_, state_);
    d.blink_on = blink_on_;
    return d;
}
