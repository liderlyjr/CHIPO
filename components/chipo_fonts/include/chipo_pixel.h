#pragma once

#include <cstdint>

#include "lvgl.h"

/**
 * CHIPO pixel art: small pictures made of square blocks, painted as flat rectangles (neighbouring blocks go in one
 * rectangle). No images, no opacity layers, no rotation: cheap to draw at any size. The pictures come from
 * scripts/gen_icons.py. LVGL task only.
 */
struct ChipoSprite {
    const char* name;
    uint8_t w, h;              // blocks
    const char* const* rows;   // one letter per block, see scripts/gen_icons.py
};

// The picture called `name` ("clock", "sun_a", "heart"...) or nullptr.
const ChipoSprite* ChipoFindSprite(const char* name);

// Paints a sprite with its top left corner at (x, y), `cell` px per block, tinted blocks in `tint`.
void ChipoDrawSprite(lv_layer_t* layer, const ChipoSprite& sprite, int x, int y, int cell, uint32_t tint, lv_opa_t opa = LV_OPA_COVER);

// An object that shows a sprite. Its size follows the sprite. Not clickable.
lv_obj_t* ChipoSpriteCreate(lv_obj_t* parent, const ChipoSprite* sprite, int cell, uint32_t tint);
// Changes what it shows; repaints only when something is different.
void ChipoSpriteSet(lv_obj_t* obj, const ChipoSprite* sprite, int cell, uint32_t tint, lv_opa_t opa = LV_OPA_COVER);

// The digits of the clock and the battery: 3 x 5 blocks. '0'-'9', '-' and ' '.
void ChipoDrawDigit(lv_layer_t* layer, char glyph, int x, int y, int cell, lv_color_t color);
