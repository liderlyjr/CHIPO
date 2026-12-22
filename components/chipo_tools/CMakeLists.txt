# CHIPO TOOLS: info strip (time + weather), pomodoro ring, shake, spirit level, Gravity Ball, artificial horizon, DrawPanel, subtitles.
idf_component_register(
    SRCS chipo_tools_logic.cpp chipo_tools.cpp chipo_icons.cpp
    INCLUDE_DIRS "include"
    REQUIRES chipo_drive chipo_face chipo_fonts lvgl log heap
)
