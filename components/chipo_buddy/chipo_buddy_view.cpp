#include "chipo_buddy_view.h"

#include <cstring>

namespace {

// The digits are 3 x 5 blocks, like the block eyes: "00:00" is 17 blocks wide (3+1+3+1+1+1+3+1+3).
constexpr int kCell = 26, kCellTurned = 27, kClockCells = 17;
constexpr int kLetterCell = 9, kLetterGap = 26;  // AM / PM: blocks of 9 px, this far under the digits
constexpr int kRadius = 5;
// Segments: 0 top, 1 top-right, 2 bottom-right, 3 bottom, 4 bottom-left, 5 top-left, 6 middle.
constexpr uint8_t kMask[10] = {0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
                               0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111};

uint8_t MaskOf(char c) { return c >= '0' && c <= '9' ? kMask[c - '0'] : 0; }

lv_obj_t* Rect(lv_obj_t* parent, int x, int y, int w, int h, int radius) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return o;
}

lv_color_t Dimmed(uint32_t rgb, int brightness) {
    return lv_color_mix(lv_color_hex(rgb), lv_color_black(), static_cast<uint8_t>(brightness));
}

// One solid block bar. Always opaque: neighbouring bars share the corner blocks, and a flat fill is the cheapest thing
// the renderer can draw (the old glowing tubes needed a gradient and a software shadow for every bar).
void StyleLit(lv_obj_t* o, uint32_t rgb, int brightness, bool lit) {
    if (lit) lv_obj_set_style_bg_color(o, Dimmed(rgb, brightness), 0);
    const lv_opa_t opa = lit ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (lv_obj_get_style_bg_opa(o, LV_PART_MAIN) != opa) lv_obj_set_style_bg_opa(o, opa, 0);
}

lv_obj_t* Text(lv_obj_t* parent, const lv_font_t* font) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, "");
    if (font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_remove_flag(l, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return l;
}

}  // namespace

bool ChipoBuddyView::Create(lv_obj_t* parent, const lv_font_t* font) {
    if (root_ || !parent) return false;
    int32_t w = lv_obj_get_width(parent), h = lv_obj_get_height(parent);
    if (w <= 0) w = 480;
    if (h <= 0) h = 480;
    screen_w_ = static_cast<int>(w);
    screen_h_ = static_cast<int>(h);
    root_ = lv_obj_create(parent);
    if (!root_) return false;
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, w, h);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(root_, EventCallback, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(root_, EventCallback, LV_EVENT_LONG_PRESSED, this);

    for (auto& row : seg_) for (auto& o : row) o = Rect(root_, 0, 0, 1, 1, 1);
    for (auto& o : dot_) o = Rect(root_, 0, 0, 1, 1, 1);
    for (auto& o : prog_) {
        o = Rect(root_, 0, 0, 1, 1, 2);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    for (auto& o : ampm_) {
        o = Rect(root_, 0, 0, 1, 1, 2);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    caption_ = Text(root_, font);
    lv_obj_set_width(caption_, w - 40);
    footer_ = Text(root_, font);
    lv_obj_set_width(footer_, w - 40);
    BuildGeometry();
    return true;
}

// Digits are laid out on a logical canvas: the screen itself (portrait) or the screen turned on its side
// (landscape). Rectangles stay rectangles when turned by 90 degrees, so no rotated layer
// is needed: only the position and size of each segment change.
void ChipoBuddyView::BuildGeometry() {
    const bool turned = rotation_ != 0;
    const int lw = turned ? screen_h_ : screen_w_, lh = turned ? screen_w_ : screen_h_;
    const int c = turned ? kCellTurned : kCell;
    const int dh = 5 * c;
    const int x0 = (lw - kClockCells * c) / 2;
    const int y0 = (lh - dh) / 2;
    int x = x0 - shift_ * c;
    auto put = [&](lv_obj_t* o, int lx, int ly, int w, int h, int radius) {
        int sx = lx, sy = ly, sw = w, sh = h;
        if (rotation_ == 1) {  // turned clockwise: the screen's right edge is now up
            sx = screen_w_ - ly - h; sy = lx; sw = h; sh = w;
        } else if (rotation_ == 2) {  // turned counter-clockwise
            sx = ly; sy = screen_h_ - lx - w; sw = h; sh = w;
        }
        lv_obj_set_pos(o, sx, sy);
        lv_obj_set_size(o, sw, sh);
        lv_obj_set_style_radius(o, radius, 0);
    };
    for (int d = 0; d < 4; ++d) {
        put(seg_[d][0], x, y0, 3 * c, c, kRadius);
        put(seg_[d][6], x, y0 + 2 * c, 3 * c, c, kRadius);
        put(seg_[d][3], x, y0 + 4 * c, 3 * c, c, kRadius);
        put(seg_[d][5], x, y0, c, 3 * c, kRadius);
        put(seg_[d][1], x + 2 * c, y0, c, 3 * c, kRadius);
        put(seg_[d][4], x, y0 + 2 * c, c, 3 * c, kRadius);
        put(seg_[d][2], x + 2 * c, y0 + 2 * c, c, 3 * c, kRadius);
        x += 4 * c;
        if (d == 1) {
            put(dot_[0], x, y0 + c, c, c, kRadius);
            put(dot_[1], x, y0 + 3 * c, c, c, kRadius);
            x += 2 * c;
        }
    }
    for (int i = 0; i < kProgressBlocks; ++i) put(prog_[i], x0 + i * c + 2, y0 + dh + 40, c - 4, 12, 2);
    // "AM" / "PM": 3 + 1 + 5 small blocks, flush with the right edge of the last digit.
    {
        const int l = kLetterCell, ax = x - c - 9 * l, ay = y0 + dh + kLetterGap, mx = ax + 4 * l;
        put(ampm_[0], ax, ay, l, 5 * l, 2);
        put(ampm_[1], ax, ay, 3 * l, l, 2);
        put(ampm_[2], ax, ay + 2 * l, 3 * l, l, 2);
        put(ampm_[3], ax + 2 * l, ay, l, (meridiem_ == 1 ? 3 : 5) * l, 2);  // P closes in the middle, A reaches the floor
        put(ampm_[4], mx, ay, l, 5 * l, 2);
        put(ampm_[5], mx + 4 * l, ay, l, 5 * l, 2);
        put(ampm_[6], mx + l, ay + l, l, l, 0);
        put(ampm_[7], mx + 2 * l, ay + 2 * l, l, l, 0);
        put(ampm_[8], mx + 3 * l, ay + l, l, l, 0);
    }
    if (turned) {
        lv_obj_add_flag(caption_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(footer_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(caption_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(footer_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(caption_, LV_ALIGN_TOP_MID, 0, y0 - 78);
        lv_obj_align(footer_, LV_ALIGN_TOP_MID, 0, y0 + dh + (meridiem_ >= 0 ? 88 : 68));
    }
}

void ChipoBuddyView::SetRotation(int rotation) {
    if (rotation < 0 || rotation > 2) rotation = 0;
    if (root_ && fx_ == Fx::Out) {  // do not turn the digits that are fading out
        pending_rotation_ = rotation == rotation_ ? -1 : rotation;
        return;
    }
    if (!root_ || rotation == rotation_) return;
    rotation_ = rotation;
    BuildGeometry();
}

void ChipoBuddyView::Destroy() {
    if (fx_timer_) { lv_timer_delete(fx_timer_); fx_timer_ = nullptr; }
    fx_ = Fx::None;
    pending_rotation_ = -1;
    if (root_) lv_obj_delete(root_);
    root_ = caption_ = footer_ = nullptr;
    for (auto& row : seg_) for (auto& s : row) s = nullptr;
    dot_[0] = dot_[1] = nullptr;
    for (auto& o : prog_) o = nullptr;
    for (auto& o : ampm_) o = nullptr;
    meridiem_ = -1;
    shift_ = 0;
    prog_shown_ = -2;
    shown_ = false;
    have_applied_ = false;
    rotation_ = 0;
}

void ChipoBuddyView::Show(const BuddyScreen& s) {
    if (!root_) return;
    if (!shown_) {
        const bool was_leaving = fx_ == Fx::Out;
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
        shown_ = true;
        have_applied_ = false;
        if (was_leaving) {  // came back mid fade-out: just show it (turned the way it was last asked)
            StartFx(Fx::None);
            if (pending_rotation_ >= 0) { rotation_ = pending_rotation_; BuildGeometry(); }
            pending_rotation_ = -1;
        }
        else StartFx(Fx::In);
    }
    const int shift = s.meridiem < 0 ? 0 : s.digits[0] == ' ' ? 2 : 1;
    const bool letters = s.meridiem != meridiem_;
    if (shift != shift_ || letters) {
        shift_ = shift;
        meridiem_ = s.meridiem;
        for (auto* o : ampm_) {
            if (meridiem_ < 0) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
        }
        BuildGeometry();
    }
    const bool restyle = !have_applied_ || s.color != applied_.color || s.brightness != applied_.brightness;
    for (int d = 0; d < 4; ++d) {
        if (!restyle && s.digits[d] == applied_.digits[d]) continue;
        const uint8_t mask = MaskOf(s.digits[d]);
        const uint8_t before = MaskOf(applied_.digits[d]);
        for (int k = 0; k < 7; ++k) {
            const bool lit = ((mask >> k) & 1) != 0;
            if (!restyle && lit == (((before >> k) & 1) != 0)) continue;  // only the bars that change are repainted
            StyleLit(seg_[d][k], s.color, s.brightness, lit);
        }
    }
    if (restyle || s.colon != applied_.colon) {
        for (lv_obj_t* dot : dot_) {
            StyleLit(dot, s.color, s.brightness, s.colon);
        }
    }
    if (meridiem_ >= 0 && (restyle || letters)) {
        for (auto* o : ampm_) StyleLit(o, s.color, s.brightness, true);
    }
    if (!have_applied_ || std::strcmp(s.caption, applied_.caption) != 0 || restyle) {
        lv_label_set_text(caption_, s.caption);
        lv_obj_set_style_text_color(caption_, Dimmed(s.color, s.brightness), 0);
    }
    if (!have_applied_ || std::strcmp(s.footer, applied_.footer) != 0 || restyle) {
        lv_label_set_text(footer_, s.footer);
        lv_obj_set_style_text_color(footer_, Dimmed(0xB8A8CC, s.brightness * 3 / 4 < 100 ? 100 : s.brightness * 3 / 4), 0);
    }
    const int prog = rotation_ != 0 ? -1 : (s.progress > kProgressBlocks ? kProgressBlocks : s.progress);
    if (prog != prog_shown_ || restyle) {
        for (int i = 0; i < kProgressBlocks; ++i) {
            if (prog < 0) { lv_obj_add_flag(prog_[i], LV_OBJ_FLAG_HIDDEN); continue; }
            const bool on = i < prog;
            if (restyle || prog_shown_ < 0 || on != (i < prog_shown_)) {
                lv_obj_set_style_bg_opa(prog_[i], LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(prog_[i], Dimmed(s.color, on ? s.brightness : s.brightness / 6), 0);
            }
            lv_obj_remove_flag(prog_[i], LV_OBJ_FLAG_HIDDEN);
        }
        prog_shown_ = prog;
    }
    applied_ = s;
    // The caption / footer pointers may be temporaries: keep nothing that points outside.
    applied_.caption = "";
    applied_.footer = "";
    caption_text_.assign(s.caption);
    footer_text_.assign(s.footer);
    applied_.caption = caption_text_.c_str();
    applied_.footer = footer_text_.c_str();
    have_applied_ = true;
}

void ChipoBuddyView::Hide() {
    if (root_ && shown_) StartFx(Fx::Out);  // hidden for real when the switch-off animation ends
    shown_ = false;
    have_applied_ = false;
}

namespace {
constexpr uint32_t kFxTickMs = 30;
constexpr int kInDigitMs = 70, kInSegMs = 18;    // appear: per digit, per bar (each bar pops in whole)
constexpr int kOutDigitMs = 45, kOutSegMs = 12;  // disappear
constexpr int kSegRank[7] = {0, 1, 3, 6, 4, 2, 5};  // a, b, c, d, e, f, g: top first, then round the digit
}  // namespace

void ChipoBuddyView::SetPieceOpa(lv_obj_t* o, int opa) {
    // Setting a style repaints the object even when nothing changes: skip what is already right.
    if (o && lv_obj_get_style_opa(o, LV_PART_MAIN) != static_cast<lv_opa_t>(opa)) lv_obj_set_style_opa(o, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
}

void ChipoBuddyView::StartFx(Fx fx) {
    fx_ = fx;
    fx_t0_ = lv_tick_get();
    if (fx == Fx::None) {
        if (fx_timer_) { lv_timer_delete(fx_timer_); fx_timer_ = nullptr; }
        for (auto& row : seg_) for (auto* o : row) SetPieceOpa(o, 255);
        for (auto* o : dot_) SetPieceOpa(o, 255);
        for (auto* o : prog_) SetPieceOpa(o, 255);
        for (auto* o : ampm_) SetPieceOpa(o, 255);
        SetPieceOpa(caption_, 255);
        SetPieceOpa(footer_, 255);
        return;
    }
    if (!fx_timer_) {
        fx_timer_ = lv_timer_create(FxTimerCallback, kFxTickMs, this);
        // No timer to animate with: jump to the end of the effect, so the digits are never left invisible
        // (switch-on) or half faded and still shown (switch-off).
        if (!fx_timer_) fx_t0_ = lv_tick_get() - 10000;
    }
    StepFx();
}

void ChipoBuddyView::FxTimerCallback(lv_timer_t* t) {
    auto* self = static_cast<ChipoBuddyView*>(lv_timer_get_user_data(t));
    if (self) self->StepFx();
}

void ChipoBuddyView::StepFx() {
    if (!root_ || fx_ == Fx::None) return;
    const int t = static_cast<int>(lv_tick_get() - fx_t0_);
    int last = 0;
    // Block by block, whole blocks only: nothing fades, so every bar is painted once and the effect stays smooth.
    if (fx_ == Fx::In) {
        for (int d = 0; d < 4; ++d)
            for (int k = 0; k < 7; ++k) {
                const int delay = d * kInDigitMs + kSegRank[k] * kInSegMs;
                SetPieceOpa(seg_[d][k], t >= delay ? 255 : 0);
                last = delay > last ? delay : last;
            }
        for (auto* o : dot_) SetPieceOpa(o, t >= 2 * kInDigitMs ? 255 : 0);
        for (int i = 0; i < kProgressBlocks; ++i) SetPieceOpa(prog_[i], t >= 100 + i * 16 ? 255 : 0);
        for (int i = 0; i < 9; ++i) SetPieceOpa(ampm_[i], t >= (i < 4 ? 300 : 370) ? 255 : 0);  // A or P, then M
        SetPieceOpa(caption_, t >= 60 ? 255 : 0);
        SetPieceOpa(footer_, t >= 300 ? 255 : 0);
        if (t >= last && t >= 400) StartFx(Fx::None);
        return;
    }
    // Out: right-most digit first, each digit in reverse order; the colon goes last.
    for (int d = 0; d < 4; ++d)
        for (int k = 0; k < 7; ++k) {
            const int delay = (3 - d) * kOutDigitMs + (6 - kSegRank[k]) * kOutSegMs;
            SetPieceOpa(seg_[d][k], t >= delay ? 0 : 255);
            last = delay > last ? delay : last;
        }
    const int colon_delay = 4 * kOutDigitMs + 60;
    for (auto* o : dot_) SetPieceOpa(o, t >= colon_delay ? 0 : 255);
    for (auto* o : prog_) SetPieceOpa(o, 0);
    for (auto* o : ampm_) SetPieceOpa(o, 0);
    SetPieceOpa(caption_, 0);
    SetPieceOpa(footer_, 0);
    if (t >= last && t >= colon_delay + 40) {
        lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
        StartFx(Fx::None);  // back to full opacity for the next time it shows
        if (pending_rotation_ >= 0) { rotation_ = pending_rotation_; BuildGeometry(); }
        pending_rotation_ = -1;
    }
}

void ChipoBuddyView::EventCallback(lv_event_t* e) {
    auto* self = static_cast<ChipoBuddyView*>(lv_event_get_user_data(e));
    if (self && self->touch_) self->touch_(lv_event_get_code(e) == LV_EVENT_LONG_PRESSED);
}

ChipoBuddyView::DebugInfo ChipoBuddyView::Debug() const {
    DebugInfo d{};
    d.shown = shown_;
    d.color = applied_.color;
    d.rotation = rotation_;
    d.meridiem = have_applied_ ? applied_.meridiem : -1;
    d.brightness = have_applied_ ? applied_.brightness : 0;
    d.fx = static_cast<int>(fx_);
    d.root_visible = root_ && !lv_obj_has_flag(root_, LV_OBJ_FLAG_HIDDEN);
    d.colon_on = have_applied_ && applied_.colon;
    for (int i = 0; i < 4; ++i) {
        d.digits[i] = have_applied_ ? applied_.digits[i] : ' ';
        for (int k = 0; k < 7; ++k) d.lit_segments += have_applied_ && ((MaskOf(applied_.digits[i]) >> k) & 1);
    }
    d.digits[4] = 0;
    return d;
}
