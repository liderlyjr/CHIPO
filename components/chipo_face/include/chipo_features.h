#pragma once
// CHIPO build profile.
//   CHIPO_LITE 1 (default since 0.7.11): face + XiaoZhi, level / gravity / horizon / whiteboard, weather
//                (temperature under the face) and the time modes (clock, night, pomodoro, timer, stopwatch).
//                Everything else is not started.
//   CHIPO_LITE 0: the full 0.7.10 feature set (Home Assistant, games, pet, reminders,
//                ambient sounds, scenes). All of that code is still in the repository: only its start-up is gated.
// To restore everything set CHIPO_LITE to 0 here (or build with -DCHIPO_LITE=0).
#ifndef CHIPO_LITE
#define CHIPO_LITE 1
#endif

// Face look. CHIPO_FACE_PIXEL 1 (default with the lite profile): eyes only, no pupils, mouth or brows, drawn as big
// square "pixels" that snap to a grid, so the screen repaints rarely and the animation is cheap.
// CHIPO_FACE_PIXEL 0: the original animated face. Both live in chipo_face.cpp.
#ifndef CHIPO_FACE_PIXEL
#define CHIPO_FACE_PIXEL CHIPO_LITE
#endif
