#pragma once

#include <cstdint>

#include "chipo_settings_logic.h"
#include "lvgl.h"

/**
 * The battery indicator in the look of the clock: a battery of four blocks and the percentage in 3 x 5 block digits.
 * One object that paints rectangles on a 4 px grid, so it turns by 90 degrees (like the clock) without a rotated layer.
 */
class ChipoBatteryIcon {
public:
    struct Place {
        // Corner: top right (over the face). Clock: centred over the digits. UnderFace: centred above the bottom line
        // (a hat covers the top).
        enum class Where : uint8_t { Corner, Clock, UnderFace } where = Where::Corner;
        int rotation = 0;       // 0 upright, 1 / 2 lying on a side: same meaning as the BUDDY clock
        int brightness = 100;   // percent: dimmed at night
        bool hidden = false;    // something else needs that spot (subtitles)
    };

    bool Create(lv_obj_t* parent, int screen_w, int screen_h);
    void Destroy();
    bool created() const { return obj_ != nullptr; }
    void Set(const BatteryView& battery, bool visible);
    void Move(const Place& place);
    void Tick(uint32_t now_ms);  // charging: the block being filled blinks. Nearly empty: the last block blinks

    struct DebugInfo {
        bool shown;
        int x, y, w, h;
        int rotation;
        int blocks;     // solid blocks
        bool blink_on;
    };
    DebugInfo Debug() const;

private:
    static void DrawCallback(lv_event_t* e);
    void Draw(lv_event_t* e) const;
    void Layout();
    int Units() const;      // length in grid units with the present content

    lv_obj_t* obj_ = nullptr;
    int screen_w_ = 480, screen_h_ = 480;
    BatteryState state_ = BatteryState::Unknown;
    int percent_ = 0;
    bool visible_ = false, blink_on_ = true;
    Place place_;
};
