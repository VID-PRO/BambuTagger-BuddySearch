#pragma once

#include <Arduino.h>
#include <stdint.h>

// Drives the WS2812B cabinet strip. Two pixels per spool, serpentine layout.
void buddyLedsBegin();
void buddyLedsTask(void *param);
