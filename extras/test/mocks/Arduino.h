// Minimal stand-in for the Arduino core, used to run the library on a PC.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>

unsigned long millis();
uint32_t esp_random();

// A critical section must never be entered twice, nor held while the library
// calls ESP-NOW or the sketch. The mock aborts the test if that happens.
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0

extern int criticalDepth;

inline void portENTER_CRITICAL(portMUX_TYPE *) { if (criticalDepth++ != 0) abort(); }
inline void portEXIT_CRITICAL(portMUX_TYPE *) { if (--criticalDepth != 0) abort(); }
