#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/i2s.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_I2S_BCLK 13
#define PIN_I2S_LRC 14
#define PIN_I2S_DOUT 12

bool I2S_Init(uint32_t sampleRate);
size_t I2S_Write(const uint8_t* data, size_t numBytes);
