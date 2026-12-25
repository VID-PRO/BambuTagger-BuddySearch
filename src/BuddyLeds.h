#pragma once

#include <Arduino.h>
#include <stdint.h>

// Drives the WS2812B cabinet strips (one GPIO and one raster per shelf).
// Each spool uses pixels_per_spool pixels in serpentine order.
void buddyLedsBegin();
void buddyLedsTask(void *param);
