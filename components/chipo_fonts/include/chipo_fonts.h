#pragma once
#include "lvgl.h"
/**
 * The CHIPO typeface: Jersey 10 (SIL Open Font License, see OFL.txt), a pixel font that matches the block eyes.
 * One bit per pixel and sizes that are whole multiples of its grid (2 and 3 screen pixels per font pixel), so it is
 * crisp and cheap to draw. ASCII plus the Spanish letters and signs.
 */
#ifdef __cplusplus
extern "C" {
#endif
extern const lv_font_t chipo_font_36;  // texts
extern const lv_font_t chipo_font_54;  // titles and big numbers
#ifdef __cplusplus
}
#endif
