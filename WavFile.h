#pragma once

#include <stddef.h>
#include <stdint.h>

struct WavInfo {
  uint16_t audioFormat = 0;
  uint16_t channels = 0;
  uint32_t sampleRate = 0;
  uint16_t bitsPerSample = 0;
  uint32_t dataOffset = 0;
  uint32_t dataSize = 0;
};

bool ParseWavHeader(const uint8_t* buffer, size_t length, WavInfo& info, const char*& errorMessage);
bool ValidateWavFormat(const WavInfo& info, const char*& errorMessage);
size_t ConvertPcmChunkToStereo16(const uint8_t* input,
                                 size_t inputLength,
                                 const WavInfo& info,
                                 int16_t* output,
                                 size_t outputCapacitySamples);
