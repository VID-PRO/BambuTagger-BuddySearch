#pragma once

#include <Arduino.h>
#include <stdint.h>

// Drives the WS2812B cabinet strips (one GPIO per shelf). Two pixels per spool,
// serpentine layout, shared highlight colour/brightness/pulse.
void buddyLedsBegin();
void buddyLedsTask(void *param);
void buddyLedsSetOtaActive(bool active);
