#include "chipo_pixel.h"

#include <cstring>

namespace {
#include "chipo_sprites.inc"

uint32_t Darker(uint32_t rgb) { return ((rgb >> 1) & 0x7F7F7F); }

uint32_t ColorOf(char c, uint32_t tint) {
    switch (c) {
    case 'X': return tint;
    case 'x': return Darker(tint);
    case 'w': return 0xFFFFFF;
    case 'g': return 0x96A0B4;
    case 'd': return 0x50586E;
    case 'k': return 0x100E18;
    case 'y': return 0xFFD14D;
    case 'o': return 0xFFA032;
    case 'b': return 0x6EC6FF;
    case 'l': return 0xDEE2FF;
    case 'G': return 0x5ADC6E;
    case 'r': return 0xE62D32;
    case 'e': return 0x96141E;
    default: return 0xFF00FF;
    }
}

struct SpriteState {
    const ChipoSprite* sprite;
    int cell;
    uint32_t tint;
    lv_opa_t opa;
};

void SpriteEvent(lv_event_t* e) {
    auto* st = static_cast<SpriteState*>(lv_event_get_user_data(e));
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {
        delete st;
        return;
    }
    if (!st->sprite) return;
    lv_area_t a;
    lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_target(e)), &a);
    ChipoDrawSprite(lv_event_get_layer(e), *st->sprite, a.x1, a.y1, st->cell, st->tint, st->opa);
}
}  // namespace

const ChipoSprite* ChipoFindSprite(const char* name) {
    if (!name) return nullptr;
    for (const ChipoSprite& s : kSprites) {
        if (std::strcmp(s.name, name) == 0) return &s;
    }
    return nullptr;
}

void ChipoDrawSprite(lv_layer_t* layer, const ChipoSprite& s, int x, int y, int cell, uint32_t tint, lv_opa_t opa) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = opa;
    uint32_t done[32] = {};  // blocks already painted, one bit each
    for (int r = 0; r < s.h && r < 32; ++r) {
        for (int c = 0; c < s.w; ++c) {
            const char k = s.rows[r][c];
            if (k == '.' || ((done[r] >> c) & 1)) continue;
            // The widest run from here, then as many equal rows under it as there are.
            int n = 1;
            while (c + n < s.w && s.rows[r][c + n] == k && !((done[r] >> (c + n)) & 1)) ++n;
            int m = 1;
            for (; r + m < s.h && r + m < 32; ++m) {
                int i = 0;
                while (i < n && s.rows[r + m][c + i] == k && !((done[r + m] >> (c + i)) & 1)) ++i;
                if (i < n) break;
            }
            for (int j = 0; j < m; ++j) {
                for (int i = 0; i < n; ++i) done[r + j] |= 1u << (c + i);
            }
            lv_area_t a;
            a.x1 = x + c * cell;
            a.y1 = y + r * cell;
            a.x2 = a.x1 + n * cell - 1;
            a.y2 = a.y1 + m * cell - 1;
            dsc.bg_color = lv_color_hex(ColorOf(k, tint));
            lv_draw_rect(layer, &dsc, &a);
        }
    }
}

lv_obj_t* ChipoSpriteCreate(lv_obj_t* parent, const ChipoSprite* sprite, int cell, uint32_t tint) {
    lv_obj_t* o = lv_obj_create(parent);
    if (!o) return nullptr;
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    auto* st = new SpriteState{nullptr, 0, 0, LV_OPA_COVER};
    lv_obj_set_user_data(o, st);
    lv_obj_add_event_cb(o, SpriteEvent, LV_EVENT_DRAW_MAIN, st);
    lv_obj_add_event_cb(o, SpriteEvent, LV_EVENT_DELETE, st);
    lv_obj_set_size(o, 1, 1);
    ChipoSpriteSet(o, sprite, cell, tint);
    return o;
}

void ChipoSpriteSet(lv_obj_t* obj, const ChipoSprite* sprite, int cell, uint32_t tint, lv_opa_t opa) {
    if (!obj) return;
    auto* st = static_cast<SpriteState*>(lv_obj_get_user_data(obj));
    if (!st || (st->sprite == sprite && st->cell == cell && st->tint == tint && st->opa == opa)) return;
    *st = SpriteState{sprite, cell, tint, opa};
    if (sprite) lv_obj_set_size(obj, sprite->w * cell, sprite->h * cell);
    lv_obj_invalidate(obj);
}

void ChipoDrawDigit(lv_layer_t* layer, char glyph, int x, int y, int cell, lv_color_t color) {
    // Rows from the top, bit 2 = left block.
    static constexpr uint8_t kDigit[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                                              {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
    static constexpr uint8_t kMinus[5] = {0, 0, 7, 0, 0};
    const uint8_t* rows = glyph >= '0' && glyph <= '9' ? kDigit[glyph - '0'] : glyph == '-' ? kMinus : nullptr;
    if (!rows) return;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 3; ++c) {
            if (!((rows[r] >> (2 - c)) & 1)) continue;
            int n = 1;
            while (c + n < 3 && ((rows[r] >> (2 - c - n)) & 1)) ++n;
            lv_area_t a;
            a.x1 = x + c * cell;
            a.y1 = y + r * cell;
            a.x2 = a.x1 + n * cell - 1;
            a.y2 = a.y1 + cell - 1;
            lv_draw_rect(layer, &dsc, &a);
            c += n - 1;
        }
    }
}
