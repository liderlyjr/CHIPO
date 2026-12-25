#include "chipo_tools.h"
#include "chipo_fonts.h"
#include "chipo_pixel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#ifndef CHIPO_LEVEL_MIRROR_X
#define CHIPO_LEVEL_MIRROR_X 0  // the sign of the sensor axes is not documented: flip if the bubble runs the wrong way
#endif
#ifndef CHIPO_LEVEL_MIRROR_Y
#define CHIPO_LEVEL_MIRROR_Y 0
#endif

namespace {
constexpr uint32_t kTickMs = 50;
constexpr uint32_t kIdleTickMs = 250;  // nothing open and nothing fading
constexpr int kMenuSwipePx = 50;     // horizontal drag that turns a page of the launcher / panel
constexpr uint32_t kStrokeJoinMs = 220;  // a press this soon after a release continues the stroke
constexpr int kStrokeJoinPx = 240;       // ... if it starts within this distance of the last point
constexpr int kEdgeSwipePx = 40;     // vertical drag from the top strip that opens the control panel
constexpr uint32_t kToolTickMs = 25;  // while a tool is open the screen is redrawn 40 times per second
constexpr uint32_t kPrefetchEveryMs = 10u * 60u * 1000u;
constexpr uint32_t kPrefetchRetryMs = 60u * 1000u;  // no temperature yet (no Wi-Fi, or in a conversation): try again soon
constexpr uint32_t kWeatherMaxAgeMs = 3u * 60u * 60u * 1000u;
constexpr int kStripOpa = 150;   // the strip is dim on purpose: AMOLED burn-in and it must not compete with the face
constexpr int kRingOpa = 190;
constexpr uint32_t kLilac = 0xC9A6FF, kPaleLilac = 0xE2C8FF, kPink = 0xFF6FB5, kCyan = 0x5CF0FF;
constexpr uint32_t kAmber = 0xFFB347, kGreen = 0x7CFF9E;
constexpr uint32_t kTile = 0x1B1526, kTilePressed = 0x3A2C55, kLine = 0x4A3D66;  // dark violet surfaces on pure black
constexpr int kBlockRadius = 7;  // the corner of the block eyes
constexpr int kGravityMargin = 80;  // the ball's centre stays this far from the screen edge (room for the texts)
constexpr int kRingBlocks = 24;
// Drawing colours; the palette row shows them followed by the "clear" block.
constexpr uint32_t kInk[] = {0xFFFFFF, kLilac, kCyan, kPink, kAmber};
constexpr int kInkCount = static_cast<int>(sizeof kInk / sizeof kInk[0]);

// lv_label_set_text() lays the text out and repaints it even when it is the same: only touch the label on a change.
void SetText(lv_obj_t* label, const char* text) {
    if (label && std::strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}
// Same for colours: a local style that is set again repaints the object.
void SetBg(lv_obj_t* o, uint32_t rgb) {
    const lv_color_t c = lv_color_hex(rgb);
    if (!lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}
void SetBorder(lv_obj_t* o, uint32_t rgb) {
    const lv_color_t c = lv_color_hex(rgb);
    if (!lv_color_eq(lv_obj_get_style_border_color(o, LV_PART_MAIN), c)) lv_obj_set_style_border_color(o, c, 0);
}

lv_obj_t* Plain(lv_obj_t* parent, int w, int h) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t* Label(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

void ConfigureFixedTouchObject(lv_obj_t* obj, bool clickable) {
    if (!obj) return;
    // Same fixed-surface policy used by Waveshare DrawPanel: neither the drawing area nor
    // its child canvas may scroll, bubble gestures, or hand a drag to a scrollable ancestor.
    // LVGL 9.5 accepts one lv_obj_flag_t per call; OR-ing flags promotes the value to int.
    constexpr lv_obj_flag_t fixed_flags[] = {
        LV_OBJ_FLAG_SCROLLABLE,
        LV_OBJ_FLAG_SCROLL_ELASTIC,
        LV_OBJ_FLAG_SCROLL_MOMENTUM,
        LV_OBJ_FLAG_SCROLL_ONE,
        LV_OBJ_FLAG_SCROLL_CHAIN,
        LV_OBJ_FLAG_SCROLL_ON_FOCUS,
        LV_OBJ_FLAG_SCROLL_WITH_ARROW,
        LV_OBJ_FLAG_GESTURE_BUBBLE,
        LV_OBJ_FLAG_EVENT_BUBBLE,
    };
    for (lv_obj_flag_t flag : fixed_flags) lv_obj_remove_flag(obj, flag);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
    if (clickable) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(obj, LV_OBJ_FLAG_PRESS_LOCK);
    } else {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_PRESS_LOCK);
    }
}

lv_obj_t* Circle(lv_obj_t* parent, int d, uint32_t fill, int fill_opa, uint32_t border, int border_w, int border_opa) {
    lv_obj_t* o = Plain(parent, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(o, static_cast<lv_opa_t>(fill_opa), 0);
    lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(o, border_w, 0);
    lv_obj_set_style_border_opa(o, static_cast<lv_opa_t>(border_opa), 0);
    return o;
}

lv_obj_t* Block(lv_obj_t* parent, int w, int h, uint32_t fill, int radius = kBlockRadius) {
    lv_obj_t* o = Plain(parent, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

lv_obj_t* Frame(lv_obj_t* parent, int side, uint32_t rgb, int width) {
    lv_obj_t* o = Plain(parent, side, side);
    lv_obj_set_style_radius(o, kBlockRadius, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(rgb), 0);
    lv_obj_set_style_border_width(o, width, 0);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
    return o;
}

void Show(lv_obj_t* o, bool on) {
    if (!o) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// Moves `value` towards `target` by at most `step`.
float Approach(float value, float target, float step) {
    if (value < target) return std::min(value + step, target);
    return std::max(value - step, target);
}

// The drawing canvas is a whole screen of RGB565 (460 KB at 480 x 480): it lives in PSRAM and only while it is open.
uint16_t* AllocPixels(size_t count) {
    const size_t bytes = count * sizeof(uint16_t);
#ifdef ESP_PLATFORM
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    return static_cast<uint16_t*>(p);
#else
    return static_cast<uint16_t*>(std::malloc(bytes));
#endif
}
void FreePixels(uint16_t* p) {
#ifdef ESP_PLATFORM
    heap_caps_free(p);
#else
    std::free(p);
#endif
}

// Cuts a UTF-8 string so it fits in `size` bytes (with the terminator) without splitting a character.
void CopyUtf8(char* dst, size_t size, const char* src) {
    if (size == 0) return;
    size_t n = std::min(std::strlen(src), size - 1);
    while (n > 0 && (static_cast<unsigned char>(src[n]) & 0xC0) == 0x80) --n;  // never stop in the middle of a character
    std::memcpy(dst, src, n);
    dst[n] = '\0';
}
}  // namespace

ChipoTools::ChipoTools() = default;
ChipoTools::~ChipoTools() { Stop(); }

uint32_t ChipoTools::Now() const { return hooks_.clock ? hooks_.clock() : lv_tick_get(); }

bool ChipoTools::Start(lv_obj_t* parent, Hooks hooks) {
    if (running_) return true;
    if (!parent) return false;
    hooks_ = std::move(hooks);
    parent_ = parent;
    int w = lv_obj_get_width(parent), h = lv_obj_get_height(parent);
    if (w <= 0) w = 480;
    if (h <= 0) h = 480;
    w_ = w;
    h_ = h;
    font_big_ = &chipo_font_54;
    font_mid_ = &chipo_font_36;
    font_text_ = hooks_.text_font ? hooks_.text_font() : nullptr;
    text_has_accents_ = font_text_ != nullptr;
    if (!font_text_) font_text_ = font_mid_;
    if (hooks_.load_flag) {
        info_on_ = hooks_.load_flag("tools_info", true);
        subs_on_ = hooks_.load_flag("tools_subs", false);
    }
    Build(w, h);
    if (!root_) return false;
    timer_ = lv_timer_create(TimerCallback, kTickMs, this);
    if (timer_ == nullptr) {
        // Without the tick the clock, the pomodoro ring and the tools would never update. Remove what Build()
        // made and drop the hooks, so Start() can be called again later.
        Stop();
        hooks_ = Hooks{};
        parent_ = nullptr;
        return false;
    }
    next_prefetch_ms_ = Now() + 20000;  // first silent weather download a little after start-up (Wi-Fi needs a moment)
    running_ = true;
    return true;
}

void ChipoTools::Stop() {
    if (!running_ && !root_) return;
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    Close();
    for (lv_obj_t** o : {&time_label_, &temp_row_, &ring_, &sub_, &edge_, &root_}) {
        if (*o) lv_obj_delete(*o);
        *o = nullptr;
    }
    running_ = false;
}

void ChipoTools::Build(int w, int h) {
    lv_obj_t* parent = parent_;
    const int side = std::min(w, h);

    // Pomodoro: a row of blocks along the bottom, one goes out every 25th of the period (a big arc had to be repainted
    // over the whole screen; a block is a few hundred pixels).
    ring_ = Plain(parent, kRingBlocks * 14 - 4, 10);
    lv_obj_align(ring_, LV_ALIGN_BOTTOM_MID, 0, -8);
    for (int i = 0; i < kRingBlocks; ++i) lv_obj_set_pos(Block(ring_, 10, 10, kLine, 2), i * 14, 0);
    lv_obj_add_flag(ring_, LV_OBJ_FLAG_HIDDEN);

    // Info strip: time on top, temperature below.
    time_label_ = Label(parent, font_big_, kPaleLilac);
    lv_label_set_text(time_label_, "");
    lv_obj_align(time_label_, LV_ALIGN_TOP_MID, 0, std::max(18, side / 22));
    lv_obj_add_flag(time_label_, LV_OBJ_FLAG_HIDDEN);

    temp_row_ = Plain(parent, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(temp_row_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(temp_row_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(temp_row_, 3, 0);
    temp_num_ = Label(temp_row_, font_big_, kPaleLilac);
    temp_unit_ = Label(temp_row_, font_big_, kPaleLilac);
    lv_label_set_text(temp_unit_, "\xC2\xB0" "C");
    lv_obj_align(temp_row_, LV_ALIGN_BOTTOM_MID, 0, -std::max(18, side / 22));
    lv_obj_add_flag(temp_row_, LV_OBJ_FLAG_HIDDEN);

    // Subtitles.
    sub_ = Label(parent, font_text_, kPaleLilac);
    lv_obj_set_width(sub_, w - 72);
    lv_label_set_long_mode(sub_, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(sub_, lv_font_get_line_height(font_text_) * 3 + 6);
    lv_obj_align(sub_, LV_ALIGN_BOTTOM_MID, 0, -std::max(26, side / 16));
    lv_obj_add_flag(sub_, LV_OBJ_FLAG_HIDDEN);

    // Overlay for the level, motion tools and DrawPanel.
    root_ = Plain(parent, w, h);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    ConfigureFixedTouchObject(root_, true);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(root_, RootEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(root_, RootEvent, LV_EVENT_LONG_PRESSED, this);

    // Invisible strip on the face, above everything else: swipe down from the top edge for the control panel.
    edge_ = Plain(parent, w, std::max(48, h / 9));
    lv_obj_set_pos(edge_, 0, 0);
    lv_obj_add_flag(edge_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(edge_, EdgeEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(edge_, EdgeEvent, LV_EVENT_PRESSING, this);

    caption_ = Label(root_, font_mid_, kPaleLilac);
    lv_obj_align(caption_, LV_ALIGN_TOP_MID, 0, 14);
    hint_ = Label(root_, font_mid_, kLilac);
    lv_obj_align(hint_, LV_ALIGN_BOTTOM_MID, 0, -14);

    // Level: a block in a square frame. The big number on top, what to do at the bottom.
    const int d = side - 140;
    lvl_ = Plain(root_, w, h);
    lvl_ring_ = Frame(lvl_, d, kLine, 4);
    lv_obj_align(lvl_ring_, LV_ALIGN_CENTER, 0, 0);
    for (int i = 0; i < 2; ++i) {
        lvl_cross_[i] = Block(lvl_, i == 0 ? d : 4, i == 0 ? 4 : d, 0x2A213C, 0);
        lv_obj_align(lvl_cross_[i], LV_ALIGN_CENTER, 0, 0);
    }
    lvl_target_ = Frame(lvl_, side / 7, kCyan, 5);
    lv_obj_align(lvl_target_, LV_ALIGN_CENTER, 0, 0);
    lvl_bubble_ = Block(lvl_, side / 9, side / 9, kLilac);
    lv_obj_align(lvl_bubble_, LV_ALIGN_CENTER, 0, 0);
    // Standing up: one line parallel to the real horizon. A line object, not a rotated bar: turning an object needs an
    // off-screen layer as big as the screen on every frame.
    lvl_bar_ = lv_line_create(lvl_);
    lv_obj_remove_flag(lvl_bar_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_line_width(lvl_bar_, 12, 0);
    lv_obj_set_style_line_color(lvl_bar_, lv_color_hex(kLilac), 0);
    Show(lvl_bar_, false);
    lvl_angle_ = Label(lvl_, font_big_, 0xFFFFFF);
    lv_label_set_text(lvl_angle_, "");
    lv_obj_align(lvl_angle_, LV_ALIGN_TOP_MID, 0, 10);
    Show(lvl_, false);

    // Gravity Ball: a ball follows gravity on the QMI8658 accelerometer.
    gravity_ball_ = Plain(root_, w, h);
    gravity_ball_track_ = Circle(gravity_ball_, 2 * (side / 2 - kGravityMargin) + 52, 0x000000, LV_OPA_TRANSP, kLine, 4, LV_OPA_COVER);
    lv_obj_align(gravity_ball_track_, LV_ALIGN_CENTER, 0, 0);
    // Flat colour, no gradient or shadow: the ball moves on every frame.
    gravity_ball_dot_ = Block(gravity_ball_, 44, 44, kPink, kBlockRadius);
    lv_obj_align(gravity_ball_dot_, LV_ALIGN_CENTER, 0, 0);
    Show(gravity_ball_, false);

}

// ---- opening and closing --------------------------------------------------------------------------------------------
void ChipoTools::Open(Tool tool) {
    if (!running_ || tool == Tool::None) return;
    Close();
    tool_ = tool;
    shake_.Reset();
    Show(root_, true);
    lv_obj_move_foreground(root_);
    Show(lvl_, tool == Tool::Level);
    Show(gravity_ball_, tool == Tool::GravityBall);
    Show(caption_, tool != Tool::Level);
    Show(hint_, true);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_set_style_text_color(caption_, lv_color_hex(kPaleLilac), 0);
    lv_obj_set_style_text_color(hint_, lv_color_hex(tool == Tool::Horizon ? 0xFFFFFF : 0x9A86BE), 0);
    if (tool == Tool::Horizon) lv_obj_set_style_text_color(caption_, lv_color_white(), 0);
    if (tool == Tool::Menu || tool == Tool::Panel) {
        lv_label_set_text(caption_, tool == Tool::Panel ? "Modos" : "Apps");
        Show(hint_, false);
        BuildMenu();
        MenuSetPage(0);
    } else if (tool == Tool::Level) {
        lv_label_set_text(lvl_angle_, "");
        lv_label_set_text(hint_, "Toca para calibrar");
        have_accel_ = false;
        level_zero_x_ = level_zero_y_ = 0.0f;
        level_calibrated_ = false;
        level_calibrating_ = false;
        level_calibration_count_ = 0;
        bubble_x_ = bubble_y_ = 0;
        vert_zero_deg_ = 0.0f;
        vert_calibrated_ = false;
        lvl_bar_rot_ = 1 << 20;
    } else if (tool == Tool::GravityBall) {
        lv_label_set_text(caption_, "Gravedad");
        lv_label_set_text(hint_, "Calibrando 0 %");
        gravity_x_ = gravity_y_ = gravity_vx_ = gravity_vy_ = 0.0f;
        gravity_draw_x_ = gravity_draw_y_ = 0.0f;
        gravity_shown_x_ = gravity_shown_y_ = 1 << 20;
        gravity_hint_set_ = false;
        gravity_calibration_count_ = gravity_calibration_attempts_ = 0;
        gravity_calibration_sum_x_ = gravity_calibration_sum_y_ = 0.0f;
        gravity_calibration_min_x_ = gravity_calibration_min_y_ = 0.0f;
        gravity_calibration_max_x_ = gravity_calibration_max_y_ = 0.0f;
        gravity_bias_x_ = gravity_bias_y_ = 0.0f;
        gravity_calibration_progress_ = 0;
        gravity_calibrated_ = false;
        gravity_calibration_failed_ = false;
        lv_obj_align(gravity_ball_dot_, LV_ALIGN_CENTER, 0, 0);
    } else if (tool == Tool::Horizon) {
        lv_label_set_text(caption_, "Horizonte");
        lv_label_set_text(hint_, "Toca para centrar");
        horizon_px_ = AllocPixels(static_cast<size_t>(w_) * static_cast<size_t>(h_));
        horizon_drawn_roll_ = horizon_drawn_pitch_ = 1.0e9f;  // force the first frame
        if (!horizon_px_) {
            if (hooks_.notify) hooks_.notify("No hay memoria para el horizonte");
            tool_ = Tool::None; Show(root_, false); return;
        }
        horizon_canvas_ = lv_canvas_create(root_);
        if (!horizon_canvas_) {
            FreePixels(horizon_px_); horizon_px_ = nullptr;
            tool_ = Tool::None; Show(root_, false); return;
        }
        lv_canvas_set_buffer(horizon_canvas_, horizon_px_, w_, h_, LV_COLOR_FORMAT_RGB565);
        lv_canvas_fill_bg(horizon_canvas_, lv_color_black(), LV_OPA_COVER);
        lv_obj_set_pos(horizon_canvas_, 0, 0);
        lv_obj_move_background(horizon_canvas_);
        horizon_zero_roll_ = horizon_zero_pitch_ = 0.0f;
        UpdateHorizon(Now());
        lv_obj_move_foreground(caption_);
        lv_obj_move_foreground(hint_);
    } else {
        canvas_px_ = AllocPixels(static_cast<size_t>(w_) * static_cast<size_t>(h_));
        if (!canvas_px_) {
            if (hooks_.notify) hooks_.notify("No hay memoria para dibujar");
            tool_ = Tool::None; Show(root_, false); return;
        }
        canvas_ = lv_canvas_create(root_);
        if (!canvas_) {
            FreePixels(canvas_px_); canvas_px_ = nullptr;
            tool_ = Tool::None; Show(root_, false); return;
        }
        lv_canvas_set_buffer(canvas_, canvas_px_, w_, h_, LV_COLOR_FORMAT_RGB565);
        // Waveshare DrawPanel's fixed-object policy: lock the active press to the canvas,
        // disable every scroll/gesture/event bubble flag, and hide scrollbars.
        ConfigureFixedTouchObject(canvas_, true);
        lv_canvas_fill_bg(canvas_, lv_color_black(), LV_OPA_COVER);  // a real blackboard: unlit AMOLED pixels
        lv_obj_set_pos(canvas_, 0, 0);
        lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(canvas_, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(canvas_, CanvasEvent, LV_EVENT_ALL, this);
        Show(caption_, false);
        Show(hint_, false);
        BuildPalette();
        dots_ = 0; have_pen_last_ = false; pen_down_ = false; pen_last_ms_ = 0;
    }
    if (tool_ != Tool::None) {
        if (hooks_.cover_face) hooks_.cover_face(true);
        // Drawing and the menus need the touch controller (same I2C bus as the IMU) to answer every read; the sensor
        // tools want the opposite: 50 samples/s instead of 25 for a smoother ball and bubble.
        const bool needs_touch = tool_ == Tool::Canvas || tool_ == Tool::Menu || tool_ == Tool::Panel;
        if (hooks_.pause_imu) hooks_.pause_imu(needs_touch);
        if (hooks_.fast_sampling) hooks_.fast_sampling(!needs_touch);
        if (timer_) { tick_ms_ = kToolTickMs; lv_timer_set_period(timer_, kToolTickMs); }
    }
}

void ChipoTools::OnKey() {
    // One press opens the app launcher; pressing again (or from inside an app) goes back out.
    switch (tool_) {
    case Tool::None: Open(Tool::Menu); break;
    case Tool::Menu: case Tool::Panel: Close(); break;
    default: Close(); Open(Tool::Menu); break;
    }
}

void ChipoTools::Close() {
    if (tool_ == Tool::None && !canvas_ && !horizon_canvas_) return;
    if (canvas_) {
        if (palette_) lv_obj_delete(palette_);
        lv_obj_delete(canvas_);
        canvas_ = palette_ = ink_mark_ = nullptr;
    }
    if (canvas_px_) { FreePixels(canvas_px_); canvas_px_ = nullptr; }
    if (horizon_canvas_) { lv_obj_delete(horizon_canvas_); horizon_canvas_ = nullptr; }
    if (horizon_px_) { FreePixels(horizon_px_); horizon_px_ = nullptr; }
    StopReveal();
    if (menu_) {
        lv_obj_delete(menu_);
        menu_ = nullptr;
        for (int i = 0; i < kMenuMaxPages; ++i) menu_page_[i] = menu_dot_[i] = nullptr;
    }
    pen_down_ = false; tool_ = Tool::None;
    Show(root_, false); Show(lvl_, false); Show(gravity_ball_, false);
    if (hooks_.cover_face) hooks_.cover_face(false);
    if (hooks_.pause_imu) hooks_.pause_imu(false);
    if (hooks_.fast_sampling) hooks_.fast_sampling(false);
    if (timer_) { tick_ms_ = kTickMs; lv_timer_set_period(timer_, kTickMs); }
}

// ---- voice, sensors ------------------------------------------------------------------------------------------------
bool ChipoTools::OnVoiceText(const char* text) {
    if (!running_) return false;
    const ToolsIntent intent = ParseToolsCommand(text, tool_ != Tool::None, tool_ == Tool::Canvas);
    switch (intent) {
        case ToolsIntent::None: return false;
        case ToolsIntent::Level: Open(Tool::Level); return Play("buddy_chime");
        case ToolsIntent::GravityBall: Open(Tool::GravityBall); return Play("buddy_chime");
        case ToolsIntent::Horizon: Open(Tool::Horizon); return Play("buddy_chime");
        case ToolsIntent::Canvas: Open(Tool::Canvas); return Play("buddy_chime");
        case ToolsIntent::ClearCanvas: ClearCanvas(); return Play("buddy_chime");
        case ToolsIntent::Close: Close(); return Play("buddy_chime");
        case ToolsIntent::SubtitlesOn:
            SetSubtitlesEnabled(true);
            if (hooks_.notify) hooks_.notify("Subtítulos activados");
            return Play("buddy_chime");
        case ToolsIntent::SubtitlesOff:
            SetSubtitlesEnabled(false);
            if (hooks_.notify) hooks_.notify("Subtítulos desactivados");
            return Play("buddy_chime");
        case ToolsIntent::InfoOn:
            SetInfoEnabled(true);
            if (hooks_.notify) hooks_.notify("Hora y tiempo en pantalla");
            return Play("buddy_chime");
        case ToolsIntent::InfoOff:
            SetInfoEnabled(false);
            if (hooks_.notify) hooks_.notify("Información oculta");
            return Play("buddy_chime");
    }
    return false;
}

void ChipoTools::SetInfoEnabled(bool on) {
    info_on_ = on;
    if (hooks_.save_flag) hooks_.save_flag("tools_info", on);
}

void ChipoTools::SetSubtitlesEnabled(bool on) {
    subs_on_ = on;
    if (!on) sub_hide_at_ = 0;
    if (hooks_.save_flag) hooks_.save_flag("tools_subs", on);
}

void ChipoTools::OnSample(const ImuSample& s, uint32_t now_ms) {
    if (!running_) return;
    if (!have_accel_) { ax_ = s.x; ay_ = s.y; az_ = s.z; have_accel_ = true; }
    else { ax_ += (s.x - ax_) * 0.25f; ay_ += (s.y - ay_) * 0.25f; az_ += (s.z - az_) * 0.25f; }
    if (tool_ == Tool::GravityBall && !gravity_calibrated_ && !gravity_calibration_failed_) {
        const float sx = s.x * 9.80665f, sy = s.y * 9.80665f;
        if (gravity_calibration_count_ == 0) {
            gravity_calibration_min_x_ = gravity_calibration_max_x_ = sx;
            gravity_calibration_min_y_ = gravity_calibration_max_y_ = sy;
        } else {
            gravity_calibration_min_x_ = std::min(gravity_calibration_min_x_, sx);
            gravity_calibration_max_x_ = std::max(gravity_calibration_max_x_, sx);
            gravity_calibration_min_y_ = std::min(gravity_calibration_min_y_, sy);
            gravity_calibration_max_y_ = std::max(gravity_calibration_max_y_, sy);
        }
        gravity_calibration_sum_x_ += sx;
        gravity_calibration_sum_y_ += sy;
        ++gravity_calibration_count_;
        gravity_calibration_progress_ = gravity_calibration_count_ * 100 / 200;
        if (gravity_calibration_count_ >= 200) {
            const float mean_x = gravity_calibration_sum_x_ / gravity_calibration_count_;
            const float mean_y = gravity_calibration_sum_y_ / gravity_calibration_count_;
            const bool stable = gravity_calibration_max_x_ - gravity_calibration_min_x_ <= 0.1f &&
                                gravity_calibration_max_y_ - gravity_calibration_min_y_ <= 0.1f;
            if (stable) {
                gravity_bias_x_ = mean_x;
                gravity_bias_y_ = mean_y;
                gravity_calibrated_ = true;
                gravity_calibration_progress_ = 100;
            } else if (++gravity_calibration_attempts_ >= 5) {
                // Never accept a moving board as a calibration baseline.
                gravity_calibration_failed_ = true;
                gravity_calibration_progress_ = 0;
                if (hooks_.notify) hooks_.notify("No pude calibrar. Toca para reintentar");
            } else {
                gravity_calibration_count_ = 0;
                gravity_calibration_sum_x_ = gravity_calibration_sum_y_ = 0.0f;
                gravity_calibration_progress_ = 0;
            }
        }
    }
    if (tool_ == Tool::GravityBall && gravity_calibrated_) {
        // Waveshare's worker advances the ball once per fresh IMU sample, using the raw sample.
        // Do not integrate the UI-smoothed ax_/ay_ on every LVGL tick: that repeats old data.
        gravity_sample_x_mps2_ = s.x * 9.80665f;
        gravity_sample_y_mps2_ = s.y * 9.80665f;
        float accel_x = gravity_sample_x_mps2_ - gravity_bias_x_;
        float accel_y = gravity_sample_y_mps2_ - gravity_bias_y_;
        if (std::fabs(accel_x) < 0.05f) accel_x = 0.0f;
        if (std::fabs(accel_y) < 0.05f) accel_y = 0.0f;

        // The display is rotated relative to the QMI8658 board axes:
        // X tilt controls vertical motion; Y tilt controls horizontal motion.
        const GravityBallDelta delta = GravityBallFromAccel(accel_x, accel_y);
        // Float position: truncating to int every sample dropped every step smaller than 1 px and made the ball jump.
        float x = gravity_x_ + delta.x;
        float y = gravity_y_ + delta.y;
        const float radius = static_cast<float>(std::max(1, std::min(w_, h_) / 2 - kGravityMargin));
        const float distance = std::sqrt(x * x + y * y);
        if (distance > radius) {
            const float scale = radius / distance;
            x *= scale;
            y *= scale;
        }
        gravity_x_ = x;
        gravity_y_ = y;
    }
    if (tool_ == Tool::Level && level_calibrating_) {
        if (level_calibration_count_ == 0) {
            level_calibration_min_x_ = level_calibration_max_x_ = s.x;
            level_calibration_min_y_ = level_calibration_max_y_ = s.y;
        } else {
            level_calibration_min_x_ = std::min(level_calibration_min_x_, s.x);
            level_calibration_max_x_ = std::max(level_calibration_max_x_, s.x);
            level_calibration_min_y_ = std::min(level_calibration_min_y_, s.y);
            level_calibration_max_y_ = std::max(level_calibration_max_y_, s.y);
        }
        level_calibration_sum_x_ += s.x;
        level_calibration_sum_y_ += s.y;
        level_calibration_sum_z_ += s.z;
        ++level_calibration_count_;
        if (level_calibration_count_ >= 200) {
            const float range_x = level_calibration_max_x_ - level_calibration_min_x_;
            const float range_y = level_calibration_max_y_ - level_calibration_min_y_;
            level_calibrating_ = false;
            // Waveshare's 0.1 m/s² stability window is 0.01 g in CHIPO's normalized samples.
            if (range_x <= 0.01f && range_y <= 0.01f) {
                const float mx = level_calibration_sum_x_ / level_calibration_count_;
                const float my = level_calibration_sum_y_ / level_calibration_count_;
                const float mz = level_calibration_sum_z_ / level_calibration_count_;
                const float mag = std::sqrt(mx * mx + my * my + mz * mz);
                if (mag > 0.5f && mag < 1.6f) {
                    level_zero_x_ = mx / mag;
                    level_zero_y_ = my / mag;
                    level_calibrated_ = true;
                    bubble_x_ = bubble_y_ = 0.0f;
                    if (hooks_.notify) hooks_.notify("Nivel calibrado");
                } else if (hooks_.notify) hooks_.notify("Calibración no válida");
            } else if (hooks_.notify) hooks_.notify("CHIPO se movió; vuelve a calibrar");
        }
    }
    if (!shake_.Feed(s.x, s.y, s.z, now_ms)) return;
    ++shakes_;
    // `now_ms` is the sensor's clock; everything else here runs on the UI clock.
    if (tool_ == Tool::None && hooks_.shake_other) hooks_.shake_other(Now());
}


void ChipoTools::ShowSubtitle(const char* text) {
    if (!running_ || !subs_on_ || !text || !*text) return;
    std::string shown = text_has_accents_ ? std::string(text) : FoldAccents(text);
    CopyUtf8(sub_text_, sizeof sub_text_, shown.c_str());
    lv_label_set_text(sub_, sub_text_);
    sub_visible_ = true;
    sub_opa_ = 255;
    const uint32_t ms = std::min<uint32_t>(9000u, 2800u + 55u * static_cast<uint32_t>(std::strlen(sub_text_)));
    sub_hide_at_ = Now() + ms;
    Show(sub_, true);
    lv_obj_set_style_opa(sub_, LV_OPA_COVER, 0);
}

// Calibration criteria adapted from Waveshare's Gravitysphere demo (Apache-2.0, Espressif Systems).
bool ChipoTools::CalibrateLevel() {
    if (tool_ != Tool::Level || !have_accel_) return false;
    const float mag = std::sqrt(ax_ * ax_ + ay_ * ay_ + az_ * az_);
    const LevelReading raw = LevelFromAccel(ax_, ay_, az_,
                                            CHIPO_LEVEL_MIRROR_X != 0, CHIPO_LEVEL_MIRROR_Y != 0);
    if (!raw.flat || mag < 0.5f || mag > 1.6f) {
        if (hooks_.notify) hooks_.notify("Ponme plano para calibrar");
        return false;
    }
    level_calibration_count_ = 0;
    level_calibration_sum_x_ = level_calibration_sum_y_ = level_calibration_sum_z_ = 0.0f;
    level_calibration_min_x_ = level_calibration_min_y_ = 0.0f;
    level_calibration_max_x_ = level_calibration_max_y_ = 0.0f;
    level_calibrating_ = true;
    level_calibrated_ = false;
    if (hooks_.notify) hooks_.notify("Calibrando: mantén CHIPO quieto");
    return true;
}

// ---- canvas --------------------------------------------------------------------------------------------------------
void ChipoTools::ClearCanvas() {
    if (!canvas_) return;
    lv_canvas_fill_bg(canvas_, lv_color_black(), LV_OPA_COVER);
    dots_ = 0;
    have_pen_last_ = false;
    pen_down_ = false;
}

// A row of colour blocks and a "clear" block with a cross, over the bottom of the board.
void ChipoTools::BuildPalette() {
    constexpr int kBlock = 44, kGap = 16, kCount = kInkCount + 1;
    palette_ = Plain(root_, kCount * (kBlock + kGap) - kGap, kBlock);
    lv_obj_align(palette_, LV_ALIGN_BOTTOM_MID, 0, -14);
    for (int i = 0; i < kCount; ++i) {
        lv_obj_t* b = Block(palette_, kBlock, kBlock, i < kInkCount ? kInk[i] : kTile);
        lv_obj_set_pos(b, i * (kBlock + kGap), 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(b, kGap / 2);
        lv_obj_set_user_data(b, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(b, PaletteEvent, LV_EVENT_CLICKED, this);
        if (i == kInkCount) {
            lv_obj_t* x = Label(b, font_mid_, kPaleLilac);
            lv_label_set_text(x, "X");
            lv_obj_center(x);
        }
    }
    SetInk(ink_);
}

// The chosen colour is the block with the dark square in the middle.
void ChipoTools::SetInk(int index) {
    ink_ = std::clamp(index, 0, kInkCount - 1);
    if (!palette_) return;
    if (ink_mark_) lv_obj_delete(ink_mark_);
    ink_mark_ = Block(lv_obj_get_child(palette_, ink_), 16, 16, 0x000000, 3);
    lv_obj_center(ink_mark_);
}

void ChipoTools::PaletteEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || self->tool_ != Tool::Canvas) return;
    const int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)))));
    if (i >= kInkCount) self->ClearCanvas();
    else self->SetInk(i);
}

// A round-ended 10 px stroke from the previous point (a single point draws a dot), then repaints only its box.
void ChipoTools::DrawStroke(int x0, int y0, int x1, int y1) {
    if (!canvas_px_) return;
    constexpr int kR = 5;
    const float vx = static_cast<float>(x1 - x0), vy = static_cast<float>(y1 - y0);
    const float length2 = vx * vx + vy * vy;
    const int min_x = std::max(0, std::min(x0, x1) - kR), max_x = std::min(w_ - 1, std::max(x0, x1) + kR);
    const int min_y = std::max(0, std::min(y0, y1) - kR), max_y = std::min(h_ - 1, std::max(y0, y1) + kR);
    const uint16_t ink = lv_color_to_u16(lv_color_hex(kInk[ink_]));
    for (int y = min_y; y <= max_y; ++y) {
        const float py = static_cast<float>(y - y0);
        for (int x = min_x; x <= max_x; ++x) {
            const float px = static_cast<float>(x - x0);
            const float t = length2 > 0.0f ? std::clamp((px * vx + py * vy) / length2, 0.0f, 1.0f) : 0.0f;
            const float dx = px - t * vx, dy = py - t * vy;
            if (dx * dx + dy * dy <= static_cast<float>(kR * kR)) {
                canvas_px_[static_cast<size_t>(y) * static_cast<size_t>(w_) + static_cast<size_t>(x)] = ink;
                ++dots_;
            }
        }
    }
    // The whole stroke, not just its end: a fast finger used to leave gaps that only appeared on a later repaint.
    lv_area_t area{min_x, min_y, max_x, max_y};
    lv_obj_invalidate_area(canvas_, &area);
}

void ChipoTools::AddDrawPoint(int x, int y, bool connect_to_previous) {
    if (!canvas_ || !canvas_px_) return;
    x = std::clamp(x, 0, w_ - 1);
    y = std::clamp(y, 0, h_ - 1);
    const bool join = connect_to_previous && have_pen_last_;
    if (join && x == pen_last_x_ && y == pen_last_y_) return;
    DrawStroke(join ? pen_last_x_ : x, join ? pen_last_y_ : y, x, y);
    pen_last_x_ = x;
    pen_last_y_ = y;
    have_pen_last_ = true;
    pen_last_ms_ = lv_tick_get() | 1u;
}

void ChipoTools::PenDown(int x, int y) {
    if (tool_ != Tool::Canvas) return;
    pen_down_ = true;
    // The touch controller can report a moving finger as a quick release + press pair (that left separate dots instead
    // of a line). A new press that starts shortly after the last one ended and close to it continues the same stroke.
    const uint32_t now = lv_tick_get();
    const int dx = x - pen_last_x_, dy = y - pen_last_y_;
    const bool continues = pen_last_ms_ != 0 && have_pen_last_ &&
                           now - pen_last_ms_ < kStrokeJoinMs && dx * dx + dy * dy < kStrokeJoinPx * kStrokeJoinPx;
    AddDrawPoint(x, y, continues);
}

void ChipoTools::PenMove(int x, int y) {
    if (tool_ != Tool::Canvas || !pen_down_) return;
    AddDrawPoint(x, y, true);
}

void ChipoTools::PenUp() {
    if (!pen_down_) return;
    pen_down_ = false;
    pen_last_ms_ = lv_tick_get() | 1u;  // never 0: 0 means "no previous stroke"
}

// ---- app launcher and control panel ----------------------------------------------------------------------------------
namespace {
struct GridItem { const char* label; uint32_t color; const char* id; };
// Launcher (button): the sensor tools first, then the other CHIPO apps (opened through the open_app hook).
constexpr GridItem kLauncherItems[] = {
    {"Nivel", 0x5CF0FF, "level"}, {"Gravedad", 0xFF6FB5, "gravity"}, {"Horizonte", 0x1FA9D8, "horizon"}, {"Pizarra", 0xFFB347, "canvas"},
#if !CHIPO_LITE
    {"Clima", 0x7CFF9E, "weather"}, {"Ajustes", 0xC9A6FF, "settings"}, {"Dados", 0xFFD166, "dice"}, {"Moneda", 0xE2C8FF, "coin"},
#endif
};
// Control panel (swipe down from the top edge): modes and screens that otherwise need a voice command.
constexpr GridItem kPanelItems[] = {
    {"Hora", 0x5CF0FF, "clock"}, {"Pomodoro", 0xFFB347, "pomodoro"}, {"Timer", 0x7CFF9E, "timer"},
    {"Crono", 0xFFD166, "stopwatch"}, {"Noche", 0x8C9BFF, "night"}, {"Drive", 0xFF7A6B, "drive"},
    {"Ajustes", 0xC9A6FF, "settings"}, {"Parar todo", 0xFF5C7A, "stop"},  // "stop" is two tiles wide
#if !CHIPO_LITE
    {"Visual", 0xC9A6FF, "visualizer"}, {"Acuario", 0x1FA9D8, "aquarium"},
    {"Lava", 0xFF6FB5, "lava"}, {"Baila", 0xE2C8FF, "dance"}, {"Lluvia", 0x8FB8FF, "rain"},
    {"Fuego", 0xFF8A3D, "fire"}, {"Ruido", 0xB0B8C8, "noise"}, {"Luz", 0xFFF2A8, "lamp"},
#endif
};
}  // namespace

void ChipoTools::BuildMenu() {
    if (menu_) return;
    const bool panel = tool_ == Tool::Panel;
    const GridItem* items = panel ? kPanelItems : kLauncherItems;
    const int count = panel ? static_cast<int>(sizeof kPanelItems / sizeof kPanelItems[0]) : static_cast<int>(sizeof kLauncherItems / sizeof kLauncherItems[0]);
    const int cols = panel ? 3 : 2;
    const int per_page = cols * cols;
    menu_pages_ = (count + per_page - 1) / per_page;
    menu_per_page_ = per_page;
    menu_ = Plain(root_, w_, h_);
    lv_obj_set_pos(menu_, 0, 0);
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_user_data(menu_, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
    for (lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED}) lv_obj_add_event_cb(menu_, MenuTileEvent, code, this);
    const int side = std::min(w_, h_);
    const int gap = panel ? 12 : 16;
    const int top = 58;                                            // under the title
    const int bottom = menu_pages_ > 1 ? 40 : 18;                  // room for the page dots
    const int tile_h = (h_ - top - bottom - (cols - 1) * gap) / cols;
    const int tile_w = panel ? (side - 40 - (cols - 1) * gap) / cols : tile_h;
    const int left = (w_ - (cols * tile_w + (cols - 1) * gap)) / 2;
    for (int p = 0; p < menu_pages_ && p < kMenuMaxPages; ++p) {
        menu_page_[p] = Plain(menu_, w_, h_);
        lv_obj_set_pos(menu_page_[p], 0, 0);
        for (int i = 0; i < per_page; ++i) {
            const int idx = p * per_page + i;
            if (idx >= count) break;
            if (!items[idx].id[0]) continue;  // covered by the wide tile before it
            lv_obj_t* b = lv_obj_create(menu_page_[p]);
            lv_obj_remove_style_all(b);
            const bool wide = panel && std::strcmp(items[idx].id, "stop") == 0;
            lv_obj_set_size(b, wide ? 2 * tile_w + gap : tile_w, tile_h);
            lv_obj_set_pos(b, left + (i % cols) * (tile_w + gap), top + (i / cols) * (tile_h + gap));
            lv_obj_set_style_radius(b, kBlockRadius, 0);
            lv_obj_set_style_bg_color(b, lv_color_hex(kTile), 0);
            lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(b, lv_color_hex(kTilePressed), LV_STATE_PRESSED);
            lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
            for (lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_CLICKED})
                lv_obj_add_event_cb(b, MenuTileEvent, code, this);
            lv_obj_set_user_data(b, reinterpret_cast<void*>(static_cast<intptr_t>(idx)));
            // App icon: pixel art, about half the tile high.
            const char* icon_id = std::strcmp(items[idx].id, "weather") == 0 ? "partly_a" : items[idx].id;
            if (const ChipoSprite* sprite = ChipoFindSprite(icon_id)) {
                lv_obj_t* img = ChipoSpriteCreate(b, sprite, std::max(2, tile_h / 2 / 16), items[idx].color);
                lv_obj_align(img, LV_ALIGN_CENTER, 0, -tile_h / 8);
            }
            lv_obj_t* l = Label(b, font_mid_, kPaleLilac);
            lv_label_set_text(l, items[idx].label);
            lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -tile_h / 20);
        }
    }
    for (int p = 0; p < menu_pages_ && p < kMenuMaxPages; ++p) {
        if (menu_pages_ < 2) break;  // one page: nothing to turn
        menu_dot_[p] = Block(menu_, 14, 14, kLilac, 3);
        lv_obj_add_flag(menu_dot_[p], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(menu_dot_[p], 20);
        lv_obj_add_event_cb(menu_dot_[p], MenuDotEvent, LV_EVENT_CLICKED, this);
        lv_obj_align(menu_dot_[p], LV_ALIGN_BOTTOM_MID, static_cast<int>((p - (menu_pages_ - 1) / 2.0f) * 28), -14);
    }
    menu_cur_ = 0;
    // One tile per step: the screen is painted in small pieces instead of a single big one.
    StopReveal();
    revealed_ = 0;
    reveal_timer_ = lv_timer_create([](lv_timer_t* t) {
        auto* self = static_cast<ChipoTools*>(lv_timer_get_user_data(t));
        lv_obj_t* page = self->menu_page_[0];
        if (lv_obj_t* tile = page ? lv_obj_get_child(page, self->revealed_) : nullptr) Show(tile, true);
        if (!page || ++self->revealed_ >= static_cast<int>(lv_obj_get_child_count(page))) self->StopReveal();
    }, 25, this);
    if (reveal_timer_ && menu_page_[0]) {
        for (int i = 0; i < static_cast<int>(lv_obj_get_child_count(menu_page_[0])); ++i) Show(lv_obj_get_child(menu_page_[0], i), false);
    }
}

void ChipoTools::StopReveal() {
    if (reveal_timer_) lv_timer_delete(reveal_timer_);
    reveal_timer_ = nullptr;
}

void ChipoTools::MenuSetPage(int page) {
    if (!menu_) return;
    menu_cur_ = std::clamp(page, 0, std::min(menu_pages_, kMenuMaxPages) - 1);
    for (int p = 0; p < kMenuMaxPages; ++p) {
        if (!menu_page_[p]) continue;
        Show(menu_page_[p], p == menu_cur_);
        if (menu_dot_[p]) lv_obj_set_style_bg_opa(menu_dot_[p], p == menu_cur_ ? LV_OPA_COVER : LV_OPA_30, 0);
    }
}

void ChipoTools::MenuLaunch(int index) {
    if (tool_ == Tool::Panel) {
        if (index < 0 || index >= static_cast<int>(sizeof kPanelItems / sizeof kPanelItems[0])) return;
        const char* id = kPanelItems[index].id;
        Close();
        if (std::strcmp(id, "settings") == 0) {
            if (hooks_.open_app) hooks_.open_app(id);
        } else if (hooks_.run_mode) hooks_.run_mode(id);
        return;
    }
    switch (index) {
        case 0: Open(Tool::Level); return;
        case 1: Open(Tool::GravityBall); return;
        case 2: Open(Tool::Horizon); return;
        case 3: Open(Tool::Canvas); return;
        default: break;
    }
    if (index < 0 || index >= static_cast<int>(sizeof kLauncherItems / sizeof kLauncherItems[0])) return;
    const char* id = kLauncherItems[index].id;
    Close();
    if (id && hooks_.open_app) hooks_.open_app(id);
}

void ChipoTools::MenuTileEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || (self->tool_ != Tool::Menu && self->tool_ != Tool::Panel)) return;
    const lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t* indev = lv_indev_active();
    if (code == LV_EVENT_PRESSED) {
        self->menu_dx_ = self->menu_dy_ = 0;
        self->menu_swiped_ = false;
    } else if (code == LV_EVENT_PRESSING) {
        lv_point_t v;
        if (indev) {
            lv_indev_get_vect(indev, &v);
            self->menu_dx_ += v.x;
            self->menu_dy_ += v.y;
        }
    } else if (code == LV_EVENT_RELEASED) {
        // Own swipe detection from the accumulated finger movement (LVGL's gesture event did not turn the panel pages).
        const int32_t ax = std::abs(self->menu_dx_), ay = std::abs(self->menu_dy_);
        if (ax > kMenuSwipePx && ax > ay) {
            self->menu_swiped_ = true;
            self->MenuSetPage(self->menu_cur_ + (self->menu_dx_ < 0 ? 1 : -1));
        } else if (ay > kMenuSwipePx && ay > ax && self->menu_dy_ < 0 && self->tool_ == Tool::Panel) {
            self->menu_swiped_ = true;
            self->Close();  // swipe up closes the panel
        }
    } else if (code == LV_EVENT_CLICKED) {
        if (self->menu_swiped_) return;  // the finger moved: it was a swipe, not a tap
        const intptr_t idx = reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))));
        if (idx >= 0) self->MenuLaunch(static_cast<int>(idx));
    }
}

void ChipoTools::MenuDotEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || (self->tool_ != Tool::Menu && self->tool_ != Tool::Panel)) return;
    self->MenuSetPage((self->menu_cur_ + 1) % std::max(1, self->menu_pages_));  // tapping the dots turns the page
}

// A strip along the top edge of the face: dragging it down opens the control panel.
void ChipoTools::EdgeEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || self->tool_ != Tool::None) return;
    const lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t* indev = lv_indev_active();
    if (!indev) return;
    if (code == LV_EVENT_PRESSED) {
        self->edge_dy_ = 0;
    } else if (code == LV_EVENT_PRESSING) {
        lv_point_t v;
        lv_indev_get_vect(indev, &v);
        self->edge_dy_ += v.y;
        if (self->edge_dy_ > kEdgeSwipePx) {
            self->edge_dy_ = 0;
            self->Open(Tool::Panel);
        }
    }
}

// ---- LVGL callbacks ------------------------------------------------------------------------------------------------
void ChipoTools::TimerCallback(lv_timer_t* timer) {
    auto* self = static_cast<ChipoTools*>(lv_timer_get_user_data(timer));
    self->Step(self->Now());
}

void ChipoTools::RootEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || self->tool_ == Tool::None || self->tool_ == Tool::Canvas || self->tool_ == Tool::Menu || self->tool_ == Tool::Panel) return;
    const uint32_t now = self->Now();
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) {
        self->last_long_ms_ = now;
        self->Close();
        return;
    }
    if (now - self->last_long_ms_ < 400) return;  // the release that ends a long press is not a tap
    if (self->tool_ == Tool::Level) {
        // A tap records the current flat surface as the level's zero. A long press still exits.
        const LevelReading raw = LevelFromAccel(self->ax_, self->ay_, self->az_,
                                                CHIPO_LEVEL_MIRROR_X != 0, CHIPO_LEVEL_MIRROR_Y != 0);
        if (self->have_accel_ && !raw.flat) {
            // Standing up: record the current edge angle as "level" (a tap on a surface known to be true).
            const VerticalLevelReading vert = VerticalLevelFromAccel(self->ax_, self->ay_, self->az_);
            if (vert.valid) {
                self->vert_zero_deg_ = vert.dev_deg;
                self->vert_calibrated_ = true;
                self->lvl_bar_rot_ = 1 << 20;
                if (self->hooks_.notify) self->hooks_.notify("Nivel de pie calibrado");
                return;
            }
        }
        if (!self->have_accel_ || !raw.flat) {
            if (self->hooks_.notify) self->hooks_.notify("Ponme plano o de pie para calibrar");
            return;
        }
        const float mag = std::sqrt(self->ax_ * self->ax_ + self->ay_ * self->ay_ + self->az_ * self->az_);
        if (mag < 0.5f || mag > 1.6f) return;
        self->level_zero_x_ = self->ax_ / mag;
        self->level_zero_y_ = self->ay_ / mag;
        self->level_calibrated_ = true;
        self->bubble_x_ = self->bubble_y_ = 0.0f;
        if (self->hooks_.notify) self->hooks_.notify("Nivel calibrado");
    } else if (self->tool_ == Tool::GravityBall) {
        self->gravity_calibration_count_ = self->gravity_calibration_attempts_ = 0;
        self->gravity_calibration_sum_x_ = self->gravity_calibration_sum_y_ = 0.0f;
        self->gravity_calibration_progress_ = 0;
        self->gravity_hint_set_ = false;
        self->gravity_calibrated_ = false;
        self->gravity_calibration_failed_ = false;
        self->gravity_x_ = self->gravity_y_ = 0.0f;
        if (self->hooks_.notify) self->hooks_.notify("Recalibrando");
    } else if (self->tool_ == Tool::Horizon && self->have_accel_) {
        float roll = 0.0f, pitch = 0.0f;
        if (HorizonRawAngles(self->ax_, self->ay_, self->az_, &roll, &pitch)) {
            self->horizon_zero_roll_ = roll;
            self->horizon_zero_pitch_ = pitch;
            if (self->hooks_.notify) self->hooks_.notify("Horizonte calibrado");
        }
    }
}

void ChipoTools::CanvasEvent(lv_event_t* e) {
    auto* self = static_cast<ChipoTools*>(lv_event_get_user_data(e));
    if (!self || self->tool_ != Tool::Canvas) return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
    lv_point_t p{0, 0};
    lv_indev_t* in = lv_event_get_indev(e);
    if (!in) return;
    lv_indev_get_point(in, &p);
    lv_area_t area;
    lv_obj_get_coords(self->canvas_, &area);
    const int x = p.x - area.x1;
    const int y = p.y - area.y1;
    if (code == LV_EVENT_PRESSED) self->PenDown(x, y);
    else if (code == LV_EVENT_PRESSING) {
        // Like Waveshare's _has_prev_point reset, re-entering the round
        // visible area after an outside-corner touch starts a fresh dot.
        if (self->pen_down_) self->PenMove(x, y);
        else self->PenDown(x, y);
    } else self->PenUp();
}

// ---- per tick ------------------------------------------------------------------------------------------------------
void ChipoTools::SetOpa(lv_obj_t* obj, int opa) {
    if (!obj) return;
    const auto v = static_cast<lv_opa_t>(std::clamp(opa, 0, 255));
    if (lv_obj_get_style_opa(obj, LV_PART_MAIN) != v) lv_obj_set_style_opa(obj, v, 0);
    Show(obj, opa > 0);
}

void ChipoTools::Step(uint32_t now_ms) {
    if (!running_) return;
    UpdateStrip(now_ms);
    UpdateRing(now_ms);
    if (tool_ == Tool::Level) UpdateLevel(now_ms);
    else if (tool_ == Tool::GravityBall) UpdateGravityBall(now_ms);
    else if (tool_ == Tool::Horizon) UpdateHorizon(now_ms);
    UpdateSubtitle(now_ms);
    // Nothing open and nothing fading: look at the world 4 times a second instead of 20 (a closed app costs nothing).
    if (timer_ && tool_ == Tool::None) {
        const bool settled = static_cast<int>(strip_opa_) == (strip_target_ ? static_cast<int>(kStripOpa) : 0) &&
                             static_cast<int>(ring_opa_) == (ring_target_ ? static_cast<int>(kRingOpa) : 0) && !sub_visible_;
        const uint32_t want = settled ? kIdleTickMs : kTickMs;
        if (tick_ms_ != want) { tick_ms_ = want; lv_timer_set_period(timer_, want); }
    }
}

// Time on top and temperature at the bottom; with a hat on, both on the bottom line, side by side.
void ChipoTools::PlaceStrip(int minute) {
    const bool low = hooks_.hat_on && hooks_.hat_on();
    const int drift = minute / 5;  // burn-in: the strip moves a couple of pixels every few minutes
    lv_obj_update_layout(time_label_);
    lv_obj_update_layout(temp_row_);
    const int tw = time_text_[0] ? lv_obj_get_width(time_label_) : 0;
    const int rw = temp_shown_ ? lv_obj_get_width(temp_row_) : 0;
    const int want[4] = {low, drift, tw, rw};
    if (std::equal(want, want + 4, strip_place_)) return;
    std::copy(want, want + 4, strip_place_);
    const int margin = std::max(18, std::min(w_, h_) / 22);
    const int dx = (drift % 3 - 1) * 2, dy = ((minute / 15) % 2) * 2;
    if (!low) {
        lv_obj_align(time_label_, LV_ALIGN_TOP_MID, dx, margin + dy);
        lv_obj_align(temp_row_, LV_ALIGN_BOTTOM_MID, 0, -margin);
        return;
    }
    const int gap = tw && rw ? 36 : 0;
    lv_obj_align(time_label_, LV_ALIGN_BOTTOM_MID, dx - (rw + gap) / 2, -margin - dy);
    lv_obj_align(temp_row_, LV_ALIGN_BOTTOM_MID, dx + (tw + gap) / 2, -margin - dy);
}

void ChipoTools::UpdateStrip(uint32_t now_ms) {
    // Look at the world twice a second; fade every tick.
    if (now_ms - last_strip_ms_ >= 500 || last_strip_ms_ == 0) {
        last_strip_ms_ = now_ms;
        int hour = 0, minute = 0;
        const bool have_time = hooks_.wall_time && hooks_.wall_time(&hour, &minute);
        bool calm = tool_ == Tool::None && info_on_ && have_time;
        if (calm && hooks_.face_calm) calm = hooks_.face_calm();
        if (calm && hooks_.other_screen) calm = !hooks_.other_screen();
        strip_target_ = calm;
        if (have_time) {
            char text[12];
            if (FormatClock(hour, minute, text, sizeof text) && std::strcmp(text, time_text_) != 0) {
                std::strcpy(time_text_, text);
                lv_label_set_text(time_label_, time_text_);
            }
        } else {
            time_text_[0] = '\0';
        }
        int temp = 0;
        const bool have_temp = hooks_.temperature && hooks_.temperature(&temp);
        if (have_temp && (!temp_shown_ || temp != temp_c_)) {
            temp_c_ = temp;
            char buf[8];
            std::snprintf(buf, sizeof buf, "%d", temp);
            lv_label_set_text(temp_num_, buf);
        }
        temp_shown_ = have_temp;
        PlaceStrip(minute);
        if (info_on_ && hooks_.refresh_weather && static_cast<int32_t>(now_ms - next_prefetch_ms_) >= 0) {
            next_prefetch_ms_ = now_ms + (have_temp ? kPrefetchEveryMs : kPrefetchRetryMs);
            hooks_.refresh_weather();
        }
    }
    strip_opa_ = Approach(strip_opa_, strip_target_ ? kStripOpa : 0, 14);
    SetOpa(time_label_, time_text_[0] ? static_cast<int>(strip_opa_) : 0);
    SetOpa(temp_row_, temp_shown_ ? static_cast<int>(strip_opa_) : 0);
}

void ChipoTools::UpdateRing(uint32_t now_ms) {
    if (now_ms - last_ring_ms_ >= 500 || last_ring_ms_ == 0) {
        last_ring_ms_ = now_ms;
        float frac = 0;
        bool work = true;
        bool on = tool_ == Tool::None && hooks_.pomodoro && hooks_.pomodoro(&frac, &work);
        if (on && hooks_.other_screen) on = !hooks_.other_screen();
        ring_target_ = on;
        if (on) {
            ring_value_ = static_cast<int>(std::clamp(frac, 0.0f, 1.0f) * 1000.0f + 0.5f);
            ring_work_ = work;
            const int lit = (ring_value_ * kRingBlocks + 999) / 1000;
            for (int i = 0; i < kRingBlocks; ++i) SetBg(lv_obj_get_child(ring_, i), i < lit ? (work ? kAmber : kGreen) : 0x2A213C);
        }
    }
    ring_opa_ = Approach(ring_opa_, ring_target_ ? kRingOpa : 0, 16);
    SetOpa(ring_, static_cast<int>(ring_opa_));
}

void ChipoTools::UpdateLevel(uint32_t) {
    char buf[32];
    if (!have_accel_) {
        SetText(lvl_angle_, "");
        Show(lvl_bubble_, false);
        return;
    }
    const float mag = std::sqrt(ax_ * ax_ + ay_ * ay_ + az_ * az_);
    const float zero_x = level_calibrated_ ? level_zero_x_ * mag : 0.0f;
    const float zero_y = level_calibrated_ ? level_zero_y_ * mag : 0.0f;
    level_ = LevelFromAccel(ax_ - zero_x, ay_ - zero_y, az_,
                            CHIPO_LEVEL_MIRROR_X != 0, CHIPO_LEVEL_MIRROR_Y != 0);
    const VerticalLevelReading vert = level_.flat ? VerticalLevelReading{} : VerticalLevelFromAccel(ax_, ay_, az_);
    const bool flat_view = !vert.valid;
    for (lv_obj_t* o : {lvl_ring_, lvl_cross_[0], lvl_cross_[1], lvl_target_}) Show(o, flat_view);
    Show(lvl_bar_, vert.valid);
    bool ok = false, calibrated = level_calibrated_;
    float shown_deg = level_.angle_deg;
    if (vert.valid) {
        Show(lvl_bubble_, false);
        const float zero = vert_calibrated_ ? vert_zero_deg_ : 0.0f;
        float dev = vert.dev_deg - zero;
        dev -= 90.0f * std::round(dev / 90.0f);
        ok = std::fabs(dev) < kLevelOkDeg;
        calibrated = vert_calibrated_;
        // Error from the nearest edge, like the iPhone: 0 upright, up to 45, and back to 0 when it rests on its side.
        shown_deg = std::fabs(dev);
        // The line turns against the whole turn of the screen, like the horizon of a camera: it always stays parallel
        // to the real horizon (no 90 degree jump halfway between two edges).
        const int rot = static_cast<int>(std::lround(-(vert.theta_deg - zero) * 10.0f));
        if (rot != lvl_bar_rot_) {
            lvl_bar_rot_ = rot;
            const float a = static_cast<float>(rot) * 0.1f * 0.0174532925f;
            const float r = static_cast<float>(std::min(w_, h_)) * 0.36f;
            const float dx = r * std::cos(a), dy = r * std::sin(a);
            const float ex = std::fabs(dx), ey = std::fabs(dy);
            const float sx = dx * dy < 0.0f ? -1.0f : 1.0f;  // which diagonal of its box the line follows
            lvl_pts_[0].x = 6;                 lvl_pts_[0].y = 6 + (sx > 0 ? 0.0f : 2 * ey);
            lvl_pts_[1].x = 6 + 2 * ex;        lvl_pts_[1].y = 6 + (sx > 0 ? 2 * ey : 0.0f);
            lv_line_set_points(lvl_bar_, lvl_pts_, 2);
            lv_obj_set_pos(lvl_bar_, w_ / 2 - static_cast<int>(ex) - 6, h_ / 2 - static_cast<int>(ey) - 6);
        }
        const lv_color_t c = lv_color_hex(ok ? kGreen : kLilac);
        if (!lv_color_eq(lv_obj_get_style_line_color(lvl_bar_, LV_PART_MAIN), c)) lv_obj_set_style_line_color(lvl_bar_, c, 0);
    } else {
        const int side = std::min(w_, h_);
        const float radius = static_cast<float>(side - 140) / 2.0f - static_cast<float>(side / 9) / 2.0f - 8.0f;
        const float tx = level_.flat ? level_.x * radius : 0.0f;
        const float ty = level_.flat ? level_.y * radius : 0.0f;
        bubble_x_ += (tx - bubble_x_) * 0.35f;
        bubble_y_ += (ty - bubble_y_) * 0.35f;
        ok = level_.level;
        Show(lvl_bubble_, level_.flat);
        lv_obj_align(lvl_bubble_, LV_ALIGN_CENTER, static_cast<int>(std::lround(bubble_x_)), static_cast<int>(std::lround(bubble_y_)));
        SetBg(lvl_bubble_, ok ? kGreen : kLilac);
        SetBorder(lvl_target_, ok ? kGreen : kCyan);
    }
    if (level_calibrating_) {
        SetText(hint_, "Calibrando, no lo muevas");
        return;
    }
    if (!vert.valid && !level_.flat) {
        SetText(lvl_angle_, "");
        SetText(hint_, "Ponme plano o de pie");
        return;
    }
    std::snprintf(buf, sizeof buf, "%.1f\xC2\xB0", static_cast<double>(shown_deg));
    SetText(lvl_angle_, buf);
    const lv_color_t num = lv_color_hex(ok ? kGreen : 0xFFFFFF);
    if (!lv_color_eq(lv_obj_get_style_text_color(lvl_angle_, LV_PART_MAIN), num)) lv_obj_set_style_text_color(lvl_angle_, num, 0);
    SetText(hint_, ok ? "Nivelado" : (calibrated ? "Calibrado a tu gusto" : "Toca para calibrar"));
}

void ChipoTools::UpdateGravityBall(uint32_t) {
    if (!gravity_ball_dot_) return;
    if (gravity_calibration_failed_) {
        SetText(hint_, "No se pudo. Toca otra vez");
        return;
    }
    if (!gravity_calibrated_) {
        char progress[64];
        std::snprintf(progress, sizeof progress, "Quieto y plano: %d %%", gravity_calibration_progress_);
        SetText(hint_, progress);
        return;
    }
    // The IMU delivers 25-50 samples/s; the ball is drawn every tick and eases towards the latest position.
    gravity_draw_x_ += (gravity_x_ - gravity_draw_x_) * 0.5f;
    gravity_draw_y_ += (gravity_y_ - gravity_draw_y_) * 0.5f;
    const int px = static_cast<int>(std::lround(gravity_draw_x_));
    const int py = static_cast<int>(std::lround(gravity_draw_y_));
    if (px != gravity_shown_x_ || py != gravity_shown_y_) {
        gravity_shown_x_ = px;
        gravity_shown_y_ = py;
        lv_obj_align(gravity_ball_dot_, LV_ALIGN_CENTER, px, py);
    }
    if (!gravity_hint_set_) {
        lv_label_set_text(hint_, "Toca para recalibrar");
        gravity_hint_set_ = true;
    }
}

void ChipoTools::UpdateHorizon(uint32_t) {
    if (!horizon_px_ || !horizon_canvas_ || !have_accel_) return;
    const HorizonReading reading = HorizonFromAccel(ax_, ay_, az_, horizon_zero_roll_, horizon_zero_pitch_);
    if (!reading.valid) return;
    horizon_roll_ = reading.roll_deg;
    horizon_pitch_ = reading.pitch_deg;
    // Nothing to redraw while the board is still: skips a full-screen flush (the AMOLED link and PSRAM are shared with
    // audio and Wi-Fi, so every avoided frame helps the rest of the firmware).
    if (std::fabs(horizon_roll_ - horizon_drawn_roll_) < 0.15f && std::fabs(horizon_pitch_ - horizon_drawn_pitch_) < 0.15f) return;
    const uint16_t sky = lv_color_to_u16(lv_color_hex(0x2F7DF6)), earth = lv_color_to_u16(lv_color_hex(0x8A4A1C));
    const uint16_t white = lv_color_to_u16(lv_color_hex(0xFFFFFF)), mark = lv_color_to_u16(lv_color_hex(0xFFD166));
    // Only the wedge swept by the line changes. It is repainted in strips, so a small move sends a small part of the
    // screen instead of all of it (a full frame takes the display link about 25 ms).
    HorizonSpan span[kHorizonStrips];
    const bool vertical_strips = HorizonSweep(horizon_drawn_roll_, horizon_drawn_pitch_, horizon_roll_, horizon_pitch_, w_, h_, span);
    int row0 = 0, row1 = h_ - 1;
    const bool partial = vertical_strips || span[0].valid;
    if (vertical_strips) {  // near level: only the rows between the lowest and the highest point of the wedge
        row0 = h_; row1 = -1;
        for (const HorizonSpan& s : span) { row0 = std::min(row0, s.from); row1 = std::max(row1, s.to); }
    }
    HorizonRender(horizon_px_, w_, h_, horizon_roll_, horizon_pitch_, sky, earth, white, mark, row0, row1);
    horizon_drawn_roll_ = horizon_roll_;
    horizon_drawn_pitch_ = horizon_pitch_;
    if (!partial) { lv_obj_invalidate(horizon_canvas_); return; }
    for (int i = 0; i < kHorizonStrips; ++i) {
        if (span[i].to < span[i].from) continue;
        lv_area_t a;
        const int size = vertical_strips ? w_ : h_;
        const int lo = i * size / kHorizonStrips, hi = (i + 1) * size / kHorizonStrips - 1;
        if (vertical_strips) a = lv_area_t{lo, span[i].from, hi, span[i].to};
        else a = lv_area_t{span[i].from, lo, span[i].to, hi};
        lv_obj_invalidate_area(horizon_canvas_, &a);
    }
}

void ChipoTools::UpdateSubtitle(uint32_t now_ms) {
    if (!sub_visible_) return;
    const int32_t left = static_cast<int32_t>(sub_hide_at_ - now_ms);
    if (!subs_on_ || left <= 0) {
        sub_opa_ = Approach(sub_opa_, 0, 28);
        if (sub_opa_ <= 0) {
            sub_visible_ = false;
            Show(sub_, false);
            return;
        }
    } else if (left < 400) {
        sub_opa_ = static_cast<float>(left) * 255.0f / 400.0f;
    }
    const auto opa = static_cast<lv_opa_t>(std::clamp(static_cast<int>(sub_opa_), 0, 255));
    if (lv_obj_get_style_opa(sub_, LV_PART_MAIN) != opa) lv_obj_set_style_opa(sub_, opa, 0);
}

ChipoTools::DebugInfo ChipoTools::Debug() const {
    DebugInfo d{};
    d.tool = tool_;
    d.time_low = strip_place_[0] == 1;
    d.strip_visible = time_label_ && !lv_obj_has_flag(time_label_, LV_OBJ_FLAG_HIDDEN);
    std::snprintf(d.time_text, sizeof d.time_text, "%s", time_text_);
    d.temp_visible = temp_row_ && !lv_obj_has_flag(temp_row_, LV_OBJ_FLAG_HIDDEN);
    d.temp_c = temp_c_;
    d.ring_visible = ring_ && !lv_obj_has_flag(ring_, LV_OBJ_FLAG_HIDDEN);
    d.ring_value = ring_value_;
    d.ring_work = ring_work_;
    d.level_flat = level_.flat;
    d.level_ok = level_.level;
    d.level_calibrating = level_calibrating_;
    d.level_calibrated = level_calibrated_;
    d.bubble_x = bubble_x_;
    d.bubble_y = bubble_y_;
    d.angle_deg = level_.angle_deg;
    d.gravity_x = gravity_x_; d.gravity_y = gravity_y_;
    d.horizon_roll = horizon_roll_; d.horizon_pitch = horizon_pitch_;
    d.subtitle_visible = sub_visible_ && sub_ && !lv_obj_has_flag(sub_, LV_OBJ_FLAG_HIDDEN);
    std::snprintf(d.subtitle_text, sizeof d.subtitle_text, "%s", sub_text_);
    d.canvas_dots = dots_;
    d.shakes = shakes_;
    return d;
}
