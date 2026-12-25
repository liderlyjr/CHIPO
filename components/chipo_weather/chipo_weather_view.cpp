#include "chipo_weather_view.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "chipo_pixel.h"

namespace {

constexpr uint32_t kPale = 0xE2C8FF, kDim = 0x9A86B8, kTile = 0x1B1526;  // the CHIPO panels
constexpr uint32_t kWarm = 0xFFB347, kCold = 0x6EC6FF;
constexpr int kBlockRadius = 7;
constexpr int kHeroCell = 6;    // 96 px picture
constexpr int kDigitCell = 16;  // 48 x 80 px digits
constexpr uint32_t kRevealMs = 45, kFrameMs = 600;

lv_obj_t* Label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

// Text centred on `cx` (inside `parent`).
void Centred(lv_obj_t* l, int cx, int y) {
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, cx - lv_obj_get_width(l) / 2, y);
}

// The temperature: value, how many characters, colour. Kept in the object, painted with block digits and a degree sign.
struct Number {
    char text[8];
    uint32_t color;
};
int NumberBlocks(const char* text) { return static_cast<int>(std::strlen(text)) * 4 + 2; }  // digits, gaps and the degree sign
void NumberEvent(lv_event_t* e) {
    auto* n = static_cast<Number*>(lv_event_get_user_data(e));
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {
        delete n;
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_target(e)), &a);
    lv_layer_t* layer = lv_event_get_layer(e);
    const lv_color_t color = lv_color_hex(n->color);
    int x = a.x1;
    for (const char* c = n->text; *c; ++c, x += 4 * kDigitCell) ChipoDrawDigit(layer, *c, x, a.y1, kDigitCell, color);
    // Degree sign: a small square ring of half blocks.
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    const int h = kDigitCell / 2;
    const int box[4][4] = {{0, 0, 4, 1}, {0, 3, 4, 1}, {0, 1, 1, 2}, {3, 1, 1, 2}};
    for (const auto& b : box) {
        lv_area_t r;
        r.x1 = x + b[0] * h;
        r.y1 = a.y1 + b[1] * h;
        r.x2 = r.x1 + b[2] * h - 1;
        r.y2 = r.y1 + b[3] * h - 1;
        lv_draw_rect(layer, &dsc, &r);
    }
}

const ChipoSprite* Picture(WeatherKind kind, bool is_day, bool second) {
    const char* name = "cloud";
    switch (kind) {
    case WeatherKind::Clear: name = is_day ? "sun" : "moon"; break;
    case WeatherKind::PartlyCloudy: name = is_day ? "partly" : "partly_night"; break;
    case WeatherKind::Cloudy: name = "cloud"; break;
    case WeatherKind::Fog: name = "fog"; break;
    case WeatherKind::Rain: name = "rain"; break;
    case WeatherKind::Snow: name = "snow"; break;
    case WeatherKind::Thunder: name = "storm"; break;
    }
    char full[24];
    std::snprintf(full, sizeof full, "%s_%c", name, second ? 'b' : 'a');
    return ChipoFindSprite(full);
}

uint32_t TempColor(int t) { return t >= 28 ? kWarm : t <= 5 ? kCold : 0xFFFFFF; }

}  // namespace

ChipoWeatherView::~ChipoWeatherView() { Destroy(); }

bool ChipoWeatherView::Create(lv_obj_t* parent, WeatherFonts fonts) {
    if (root_ || !parent || !fonts.small || !fonts.medium) return false;
    fonts_ = fonts;
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    // Clickable on purpose: while the weather is up it must not let touches fall through to
    // whatever is underneath. The controller closes it on any tap.
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(root_);
    width_ = lv_obj_get_width(root_);
    height_ = lv_obj_get_height(root_);
    return true;
}

void ChipoWeatherView::Destroy() {
    StopTimer();
    if (root_) lv_obj_delete(root_);
    root_ = hero_ = nullptr;
}

void ChipoWeatherView::StopTimer() {
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
}

// While it is on screen: first the blocks appear one after another, then the big picture swaps between its two frames.
void ChipoWeatherView::TimerCallback(lv_timer_t* t) {
    auto* self = static_cast<ChipoWeatherView*>(lv_timer_get_user_data(t));
    if (self->revealed_ < static_cast<int>(lv_obj_get_child_count(self->root_))) {
        lv_obj_remove_flag(lv_obj_get_child(self->root_, self->revealed_++), LV_OBJ_FLAG_HIDDEN);
        if (self->revealed_ == static_cast<int>(lv_obj_get_child_count(self->root_))) lv_timer_set_period(t, kFrameMs);
        return;
    }
    self->second_ = !self->second_;
    ChipoSpriteSet(self->hero_, Picture(self->kind_, self->is_day_, self->second_), kHeroCell, 0);
}

void ChipoWeatherView::Show() {
    if (!root_) return;
    lv_obj_move_foreground(root_);
    if (IsVisible()) return;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    revealed_ = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root_); ++i) lv_obj_add_flag(lv_obj_get_child(root_, static_cast<int32_t>(i)), LV_OBJ_FLAG_HIDDEN);
    if (!timer_) timer_ = lv_timer_create(TimerCallback, kRevealMs, this);
    if (timer_) {
        lv_timer_set_period(timer_, kRevealMs);
    } else {  // no memory for a timer: everything at once, without movement
        revealed_ = static_cast<int>(lv_obj_get_child_count(root_));
        for (int i = 0; i < revealed_; ++i) lv_obj_remove_flag(lv_obj_get_child(root_, i), LV_OBJ_FLAG_HIDDEN);
    }
}

void ChipoWeatherView::Hide() {
    StopTimer();
    if (root_) lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

bool ChipoWeatherView::IsVisible() const { return root_ && !lv_obj_has_flag(root_, LV_OBJ_FLAG_HIDDEN); }

void ChipoWeatherView::Begin(WeatherKind kind, bool is_day) {
    lv_obj_clean(root_);
    hero_ = nullptr;
    kind_ = kind;
    is_day_ = is_day;
    second_ = false;
    // New contents on a screen that is already open: they are simply there.
    revealed_ = 1000;
    if (timer_) lv_timer_set_period(timer_, kFrameMs);
}

// Picture on the left, block digits on the right, centred as a group.
void ChipoWeatherView::DrawHero(int y, const char* temp_text, uint32_t color) {
    const int picture = 16 * kHeroCell, gap = 28;
    const int number_w = NumberBlocks(temp_text) * kDigitCell;
    const int x = (width_ - picture - gap - number_w) / 2;
    hero_ = ChipoSpriteCreate(root_, Picture(kind_, is_day_, false), kHeroCell, 0);
    lv_obj_set_pos(hero_, x, y);
    lv_obj_t* n = lv_obj_create(root_);
    lv_obj_remove_style_all(n);
    lv_obj_remove_flag(n, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_size(n, number_w, 5 * kDigitCell);
    lv_obj_set_pos(n, x + picture + gap, y + (picture - 5 * kDigitCell) / 2);
    auto* data = new Number{};
    std::snprintf(data->text, sizeof data->text, "%s", temp_text);
    data->color = color;
    lv_obj_add_event_cb(n, NumberEvent, LV_EVENT_DRAW_MAIN, data);
    lv_obj_add_event_cb(n, NumberEvent, LV_EVENT_DELETE, data);
}

void ChipoWeatherView::RenderStatus(const char* title, const char* line) {
    if (!root_) return;
    Begin(WeatherKind::PartlyCloudy, true);
    lv_obj_t* l = Label(root_, title ? title : "CHIPO", fonts_.medium, kPale);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 96);
    DrawHero(160, "--", kDim);
    lv_obj_t* t = Label(root_, line ? line : "", fonts_.medium, kDim);
    lv_obj_set_width(t, width_ - 48);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 290);
}

void ChipoWeatherView::Render(const WeatherData& d) {
    if (!root_) return;
    Begin(d.kind, d.is_day);
    const int lh = lv_font_get_line_height(fonts_.small);
    const int margin = 24;
    char buf[48];

    lv_obj_t* city = Label(root_, d.city[0] ? d.city : "CHIPO", fonts_.medium, kDim);
    lv_obj_align(city, LV_ALIGN_TOP_MID, 0, 16);

    std::snprintf(buf, sizeof buf, "%d", d.temp);
    DrawHero(58, buf, TempColor(d.temp));

    lv_obj_t* cond = Label(root_, WeatherKindText(d.kind, d.is_day), fonts_.medium, kPale);
    lv_obj_align(cond, LV_ALIGN_TOP_MID, 0, 162);
    std::snprintf(buf, sizeof buf, "Máx %d   Mín %d   Sens. %d", d.hi, d.lo, d.feels);
    lv_obj_t* range = Label(root_, buf, fonts_.small, kDim);
    lv_obj_align(range, LV_ALIGN_TOP_MID, 0, 196);

    auto tile = [&](int x, int y, int w, int h) {
        lv_obj_t* o = lv_obj_create(root_);
        lv_obj_remove_style_all(o);
        lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_pos(o, x, y);
        lv_obj_set_size(o, w, h);
        lv_obj_set_style_radius(o, kBlockRadius, 0);
        lv_obj_set_style_bg_color(o, lv_color_hex(kTile), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        return o;
    };

    // ---- next hours: one tile each ---------------------------------------------------------------
    const int gap = 8, hy = 240, hh = 2 * lh + 32 + 12;
    const int cols = std::clamp(d.hour_count, 1, kWeatherHours);
    const int hw = (width_ - 2 * margin - (kWeatherHours - 1) * gap) / kWeatherHours;
    const int hx = (width_ - cols * hw - (cols - 1) * gap) / 2;
    for (int i = 0; i < d.hour_count && i < kWeatherHours; ++i) {
        const WeatherHour& h = d.hours[i];
        lv_obj_t* o = tile(hx + i * (hw + gap), hy, hw, hh);
        Centred(Label(o, h.label, fonts_.small, i == 0 ? kPale : kDim), hw / 2, 4);
        lv_obj_set_pos(ChipoSpriteCreate(o, Picture(h.kind, h.is_day, false), 2, 0), hw / 2 - 16, 4 + lh);
        std::snprintf(buf, sizeof buf, "%d°", h.temp);
        Centred(Label(o, buf, fonts_.small, TempColor(h.temp)), hw / 2 + 4, 4 + lh + 34);
    }

    // ---- next days: name and picture, then the two temperatures -----------------------------------
    const int dy = hy + hh + gap, dh = height_ - dy - 22;
    const int dw = (width_ - 2 * margin - (kWeatherDays - 1) * gap) / kWeatherDays;
    if (dh < lh + 36) return;
    for (int i = 0; i < d.day_count && i < kWeatherDays; ++i) {
        const WeatherDay& day = d.days[i];
        lv_obj_t* o = tile(margin + i * (dw + gap), dy, dw, dh);
        const int top = (dh - lh - 34) / 2;
        lv_obj_t* name = Label(o, day.name, fonts_.small, kPale);
        lv_obj_update_layout(name);
        const int nw = lv_obj_get_width(name), x = (dw - nw - 12 - 32) / 2;
        lv_obj_set_pos(name, x, top);
        lv_obj_set_pos(ChipoSpriteCreate(o, Picture(day.kind, true, false), 2, 0), x + nw + 12, top);
        std::snprintf(buf, sizeof buf, "%d°", day.hi);
        lv_obj_t* hi = Label(o, buf, fonts_.small, TempColor(day.hi));
        std::snprintf(buf, sizeof buf, "%d°", day.lo);
        lv_obj_t* lo = Label(o, buf, fonts_.small, kDim);
        Centred(hi, dw / 2 - 28, top + 34);
        Centred(lo, dw / 2 + 28, top + 34);
    }
}
