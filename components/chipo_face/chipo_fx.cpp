#include "chipo_fx.h"

#include "chipo_pixel.h"

#include <algorithm>
#include <cmath>

bool ChipoFx::Start(lv_obj_t* parent, int32_t width, int32_t height) {
    if (!parent) return false;
    if (layer_) return true;
    layer_ = lv_obj_create(parent);
    if (!layer_) return false;
    lv_obj_remove_style_all(layer_);
    lv_obj_set_size(layer_, width > 0 ? width : 480, height > 0 ? height : 480);
    lv_obj_set_pos(layer_, 0, 0);
    lv_obj_remove_flag(layer_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(layer_, LV_OBJ_FLAG_SCROLLABLE);
    for (Slot& s : slots_) {
        s = Slot{};
        s.obj = ChipoSpriteCreate(layer_, nullptr, 1, 0);
        if (!s.obj) {
            Stop();
            return false;
        }
        lv_obj_add_flag(s.obj, LV_OBJ_FLAG_HIDDEN);
    }
    return true;
}

void ChipoFx::Stop() {
    if (layer_) lv_obj_delete(layer_);
    layer_ = nullptr;
    for (Slot& s : slots_) s = Slot{};
}

void ChipoFx::Hide(Slot& slot) {
    if (!slot.shown) return;
    lv_obj_add_flag(slot.obj, LV_OBJ_FLAG_HIDDEN);
    slot.shown = false;
}

int ChipoFx::visible_slots() const {
    int n = 0;
    for (const Slot& s : slots_) n += s.shown ? 1 : 0;
    return n;
}

void ChipoFx::Render(const FxEngine& engine) {
    if (!layer_) return;
    for (int i = 0; i < FxEngine::kMax; ++i) {
        Slot& slot = slots_[i];
        const FxParticle& p = engine.at(i);
        const float alpha = FxEngine::Alpha(p);
        if (!p.alive || alpha <= 0.02f) {
            Hide(slot);
            continue;
        }
        Draw(slot, p, FxEngine::Scale(p), alpha);
    }
}

void ChipoFx::Draw(Slot& slot, const FxParticle& p, float scale, float alpha) {
    static const ChipoSprite* const kHeart = ChipoFindSprite("heart");
    static const ChipoSprite* const kBig = ChipoFindSprite("sparkle_big");
    static const ChipoSprite* const kSmall = ChipoFindSprite("sparkle_small");
    static const ChipoSprite* const kTear = ChipoFindSprite("tear");
    static const ChipoSprite* const kZzz = ChipoFindSprite("zzz");
    const ChipoSprite* sprite = kHeart;
    switch (p.kind) {
    case FxKind::Heart: break;
    case FxKind::Sparkle: sprite = scale > 0.75f ? kBig : kSmall; scale = 1.0f; break;  // twinkles between two pictures
    case FxKind::Tear: sprite = kTear; break;
    case FxKind::Zzz: sprite = kZzz; break;
    }
    // Whole blocks of 2 px or more, moved in steps of 2 px, in four strengths: few repaints and no blur.
    const int cell = std::max(2, static_cast<int>(std::lround(p.size * scale / static_cast<float>(sprite->h))));
    const int x = (static_cast<int>(std::lround(p.x)) - sprite->w * cell / 2) & ~1;
    const int y = (static_cast<int>(std::lround(p.y)) - sprite->h * cell / 2) & ~1;
    const int level = std::clamp(static_cast<int>(alpha * 4.0f) + 1, 1, 4);
    if (!slot.shown || slot.x != x || slot.y != y) lv_obj_set_pos(slot.obj, x, y);
    ChipoSpriteSet(slot.obj, sprite, cell, p.rgb, static_cast<lv_opa_t>(level * 64 - 1));
    if (!slot.shown) lv_obj_remove_flag(slot.obj, LV_OBJ_FLAG_HIDDEN);
    slot.shown = true;
    slot.x = x;
    slot.y = y;
}
