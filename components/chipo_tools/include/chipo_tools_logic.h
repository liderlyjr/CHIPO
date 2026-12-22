#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

/**
 * Pure logic of CHIPO TOOLS (no ESP-IDF, no LVGL): unit tested on a PC.
 */

// ---- Shake -------------------------------------------------------------------------------------------------------
// Counts strong jolts of the accelerometer magnitude (|a| far from 1 g). Orientation independent.
class ShakeDetector {
public:
    // Feed every accelerometer sample (g). Returns true once per recognised shake.
    bool Feed(float ax, float ay, float az, uint32_t now_ms);
    void Reset() { *this = ShakeDetector(); }

    static constexpr float kJoltG = 0.55f;          // |  |a| - 1 | above this is a jolt
    static constexpr uint32_t kJoltGapMs = 90;      // jolts closer than this are the same one
    static constexpr uint32_t kWindowMs = 1000;     // jolts must come within this window
    static constexpr int kJoltsNeeded = 4;
    static constexpr uint32_t kCooldownMs = 1500;   // after a shake nothing triggers for this long

private:
    uint32_t jolt_ms_[kJoltsNeeded] = {};
    int count_ = 0;
    uint32_t last_jolt_ms_ = 0;
    uint32_t blocked_until_ms_ = 0;
    bool had_jolt_ = false;
};

// ---- Spirit level ------------------------------------------------------------------------------------------------
struct LevelReading {
    bool flat = false;      // CHIPO lies roughly flat (gravity mostly on the screen normal): the level makes sense
    float x = 0, y = 0;     // bubble position, -1..1 (full deflection at kLevelFullDeg)
    float angle_deg = 0;    // total tilt away from horizontal
    bool level = false;     // within kLevelOkDeg
};
constexpr float kLevelFullDeg = 30.0f;  // bubble reaches the edge at 30 degrees, not 10
constexpr float kLevelMaxTiltDeg = 35.0f; // keep reporting angle/bubble until the board is steeply tilted
constexpr float kLevelOkDeg = 0.6f;
// ax, ay, az in g. The sign of the sensor axes is not documented for the board: mirror_x / mirror_y flip them.
LevelReading LevelFromAccel(float ax, float ay, float az, bool mirror_x, bool mirror_y);

// Level standing up (like the iPhone's Measure level on its edge): the screen's own horizontal line against gravity,
// relative to the nearest edge, so it works upright and lying on a side. Valid when the screen is roughly vertical.
// dev_deg: signed angle from the nearest edge; the app draws the bar turned by -dev (board feedback: +dev was inverted).
struct VerticalLevelReading {
    bool valid = false;
    float dev_deg = 0;      // -45..45 away from the nearest edge being horizontal
    float theta_deg = 0;    // -180..180 full turn of the screen against gravity (0 = upright)
    bool level = false;     // within kLevelOkDeg
};
VerticalLevelReading VerticalLevelFromAccel(float ax, float ay, float az);

// ---- Gravitysphere -----------------------------------------------------------------------------------------------
struct GravityBallDelta {
    float x = 0.0f;  // horizontal screen displacement
    float y = 0.0f;  // vertical screen displacement
};
// QMI8658 axes mapped to the display orientation. Inputs are m/s^2 after rest-bias removal.
GravityBallDelta GravityBallFromAccel(float accel_x_mps2, float accel_y_mps2);

// Accelerometer-only artificial horizon, relative to a captured neutral pose.
struct HorizonReading {
    bool valid = false;
    float roll_deg = 0.0f;
    float pitch_deg = 0.0f;
};
// Absolute angles (no neutral pose subtracted); used to capture the calibration. False when gravity is implausible.
bool HorizonRawAngles(float ax_g, float ay_g, float az_g, float* roll_deg, float* pitch_deg);
HorizonReading HorizonFromAccel(float ax_g, float ay_g, float az_g, float zero_roll_deg, float zero_pitch_deg);

// Draws the artificial horizon into a w x h RGB565 buffer: sky above, earth below, white line, yellow centre mark.
// Row by row with spans (no per-pixel maths), so a full 480 x 480 frame costs a few ms instead of ~100 ms.
void HorizonRender(uint16_t* px, int w, int h, float roll_deg, float pitch_deg,
                   uint16_t sky, uint16_t earth, uint16_t white, uint16_t mark, int row_from = 0, int row_to = -1);

// What has to be repainted when the horizon goes from one pose to the next, in kHorizonStrips strips. Returns true when
// they are columns (span = rows), false when they are rows (span = columns) or, if span[0] is not valid, when the whole
// screen has to be repainted.
constexpr int kHorizonStrips = 12;
struct HorizonSpan { int from = 0, to = -1; bool valid = false; };
bool HorizonSweep(float roll0, float pitch0, float roll1, float pitch1, int w, int h, HorizonSpan span[kHorizonStrips]);

// ---- Text helpers ------------------------------------------------------------------------------------------------
// Replaces accented letters by plain ones (for fonts that lack them): "Sí, sin duda" -> "Si, sin duda".
std::string FoldAccents(const char* utf8);
// "09:41" (24 h). Returns false when the hour/minute are out of range.
bool FormatClock(int hour, int minute, char* out, size_t size);
// 0..1 of how much of a countdown is left (clamped); total 0 gives 0.
float RemainingFraction(uint32_t remaining_ms, uint32_t total_ms);

// ---- Voice -------------------------------------------------------------------------------------------------------
enum class ToolsIntent : uint8_t {
    None,
    Level,         // "nivel", "burbuja", "modo nivel"
    GravityBall,   // "gravity ball", "pelota de gravedad"
    Horizon,       // "horizonte artificial"
    Canvas,        // "pizarra", "lienzo", "vamos a dibujar"
    ClearCanvas,   // "borra" / "limpia" (only while the canvas is open)
    SubtitlesOn,   // "activa los subtítulos"
    SubtitlesOff,  // "quita los subtítulos"
    InfoOn,        // "muestra la información"
    InfoOff,       // "oculta la información"
    Close          // "cierra", "salir", "vuelve" (only while a tool is open)
};
ToolsIntent ParseToolsCommand(const char* text, bool tool_open, bool canvas_open);
