#include "WavFile.h"

#include <string.h>

namespace {

uint16_t ReadLE16(const uint8_t* data) {
  return static_cast<uint16_t>(data[0]) |
         static_cast<uint16_t>(data[1] << 8);
}

uint32_t ReadLE32(const uint8_t* data) {
  return static_cast<uint32_t>(data[0]) |
         static_cast<uint32_t>(data[1] << 8) |
         static_cast<uint32_t>(data[2] << 16) |
         static_cast<uint32_t>(data[3] << 24);
}

}  // namespace

bool ParseWavHeader(const uint8_t* buffer, size_t length, WavInfo& info, const char*& errorMessage) {
  if (length < 44) {
    errorMessage = "WAV header is too short";
    return false;
  }

  if (memcmp(buffer + 0, "RIFF", 4) != 0 || memcmp(buffer + 8, "WAVE", 4) != 0) {
    errorMessage = "Missing RIFF/WAVE header";
    return false;
  }

  bool foundFmt = false;
  bool foundData = false;
  size_t offset = 12;

  while (offset + 8 <= length) {
    const uint8_t* chunk = buffer + offset;
    const uint32_t chunkSize = ReadLE32(chunk + 4);
    const size_t chunkDataOffset = offset + 8;
    const size_t nextChunkOffset = chunkDataOffset + chunkSize + (chunkSize & 1u);

    if (memcmp(chunk, "fmt ", 4) == 0) {
      if (nextChunkOffset > length) {
        errorMessage = "Incomplete WAV chunk in header buffer";
        return false;
      }

      if (chunkSize < 16) {
        errorMessage = "fmt chunk is too short";
        return false;
      }

      info.audioFormat = ReadLE16(buffer + chunkDataOffset + 0);
      info.channels = ReadLE16(buffer + chunkDataOffset + 2);
      info.sampleRate = ReadLE32(buffer + chunkDataOffset + 4);
      info.bitsPerSample = ReadLE16(buffer + chunkDataOffset + 14);
      foundFmt = true;
    } else if (memcmp(chunk, "data", 4) == 0) {
      info.dataOffset = static_cast<uint32_t>(chunkDataOffset);
      info.dataSize = chunkSize;
      foundData = true;
      break;
    } else if (nextChunkOffset > length) {
      errorMessage = "Incomplete WAV chunk in header buffer";
      return false;
    }

    offset = nextChunkOffset;
  }

  if (!foundFmt) {
    errorMessage = "Missing fmt chunk";
    return false;
  }

  if (!foundData) {
    errorMessage = "Missing data chunk";
    return false;
  }

  errorMessage = nullptr;
  return true;
}

bool ValidateWavFormat(const WavInfo& info, const char*& errorMessage) {
  if (info.audioFormat != 1) {
    errorMessage = "Only PCM WAV is supported";
    return false;
  }

  if (info.channels != 1 && info.channels != 2) {
    errorMessage = "Only mono or stereo WAV is supported";
    return false;
  }

  if (info.bitsPerSample != 8 && info.bitsPerSample != 16) {
    errorMessage = "Only 8-bit or 16-bit PCM WAV is supported";
    return false;
  }

  errorMessage = nullptr;
  return true;
}

size_t ConvertPcmChunkToStereo16(const uint8_t* input,
                                 size_t inputLength,
                                 const WavInfo& info,
                                 int16_t* output,
                                 size_t outputCapacitySamples) {
  size_t outIndex = 0;
  size_t inIndex = 0;

  while (outIndex + 1 < outputCapacitySamples) {
    int16_t left = 0;
    int16_t right = 0;

    if (info.bitsPerSample == 8) {
      if (info.channels == 1) {
        if (inIndex + 1 > inputLength) {
          break;
        }

        left = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
        right = left;
      } else {
        if (inIndex + 2 > inputLength) {
          break;
        }

        left = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
        right = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
      }
    } else {
      if (info.channels == 1) {
        if (inIndex + 2 > inputLength) {
          break;
        }

        left = static_cast<int16_t>(ReadLE16(input + inIndex));
        inIndex += 2;
        right = left;
      } else {
        if (inIndex + 4 > inputLength) {
          break;
        }

        left = static_cast<int16_t>(ReadLE16(input + inIndex));
        right = static_cast<int16_t>(ReadLE16(input + inIndex + 2));
        inIndex += 4;
      }
    }

    output[outIndex++] = left;
    output[outIndex++] = right;
  }

  return outIndex;
}
