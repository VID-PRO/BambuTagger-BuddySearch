#pragma once

// Backlight helpers used to hide RGB scanout glitches during flash writes or
// page rebuilds. On the headless build there is no display/backlight at all;
// the same helpers become no-ops so shared code (settings, web server) compiles
// unchanged without pulling in LovyanGFX/LVGL.
#ifdef BUDDYSEARCH_HEADLESS
inline void displayBacklightBlank() {}
inline void displayBacklightRestore() {}
#else
#include "display_driver.h"
#endif
