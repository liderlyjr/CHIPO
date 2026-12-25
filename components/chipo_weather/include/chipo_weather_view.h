#pragma once

#include "chipo_weather.h"
#include "lvgl.h"

/**
 * The weather screen in CHIPO's pixel look: city, moving picture and big block digits, the next hours and the next
 * days on tiles. Black background and flat blocks only. All methods must be called from the LVGL task (lock held).
 */
struct WeatherFonts {
    const lv_font_t* small;   // hours, days, temperatures
    const lv_font_t* medium;  // city and condition
};

class ChipoWeatherView {
public:
    ChipoWeatherView() = default;
    ~ChipoWeatherView();
    ChipoWeatherView(const ChipoWeatherView&) = delete;
    ChipoWeatherView& operator=(const ChipoWeatherView&) = delete;

    bool Create(lv_obj_t* parent, WeatherFonts fonts);
    void Destroy();

    void Render(const WeatherData& data);
    // Placeholder screen: "--" instead of a temperature plus one line of text.
    void RenderStatus(const char* title, const char* line);

    void Show();
    void Hide();
    bool IsVisible() const;
    lv_obj_t* root() const { return root_; }

private:
    static void TimerCallback(lv_timer_t* timer);
    void StopTimer();
    void Begin(WeatherKind kind, bool is_day);
    void DrawHero(int y, const char* temp_text, uint32_t color);

    lv_obj_t* root_ = nullptr;
    lv_obj_t* hero_ = nullptr;      // the big picture
    lv_timer_t* timer_ = nullptr;   // only while it is on screen
    int revealed_ = 0;              // blocks already on screen
    WeatherKind kind_ = WeatherKind::Cloudy;
    bool is_day_ = true, second_ = false;
    WeatherFonts fonts_{};
    int width_ = 0, height_ = 0;
};
