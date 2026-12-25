#pragma once

#include <Arduino.h>
#include <stddef.h>

struct LogRecord {
  uint32_t ms;
  char level;  // 'I', 'W', 'E'
  char msg[112];
};

void logInit();
void logAdd(char level, const char *fmt, ...);
size_t logSnapshot(LogRecord *out, size_t max);

#define LOG_I(...) logAdd('I', __VA_ARGS__)
#define LOG_W(...) logAdd('W', __VA_ARGS__)
#define LOG_E(...) logAdd('E', __VA_ARGS__)
