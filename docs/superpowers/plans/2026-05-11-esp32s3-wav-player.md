# ESP32-S3 WAV Player Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the SD-card demo with an ESP32-S3 LittleFS WAV player that automatically loops `/sound.wav` through a MAX98357 on `GPIO14/GPIO13/GPIO12`.

**Architecture:** Split WAV parsing and PCM sample conversion into a small pure-C++ helper so we can test the tricky format logic on the desktop with `g++`. Keep the Arduino sketch responsible for LittleFS mount/open/loop behavior, and keep the I2S wrapper responsible for ESP32-S3 TX setup for fixed `16-bit stereo` output at the WAV file's sample rate.

**Tech Stack:** Arduino core for ESP32-S3, LittleFS, legacy `driver/i2s.h`, desktop `g++` for host-side WAV parser/conversion tests.

---

### Task 1: Add a Testable WAV Header Parser

**Files:**
- Create: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.h`
- Create: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp`
- Create: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp`

- [ ] **Step 1: Write the failing test**

```cpp
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include "../WavFile.h"

static void WriteLE16(std::array<uint8_t, 44>& buffer, size_t offset, uint16_t value) {
  buffer[offset] = static_cast<uint8_t>(value & 0xFF);
  buffer[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

static void WriteLE32(std::array<uint8_t, 44>& buffer, size_t offset, uint32_t value) {
  buffer[offset] = static_cast<uint8_t>(value & 0xFF);
  buffer[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
  buffer[offset + 2] = static_cast<uint8_t>((value >> 16) & 0xFF);
  buffer[offset + 3] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

static std::array<uint8_t, 44> MakeStereo16BitHeader() {
  std::array<uint8_t, 44> header{};
  std::memcpy(header.data() + 0, "RIFF", 4);
  WriteLE32(header, 4, 36 + 4000);
  std::memcpy(header.data() + 8, "WAVE", 4);
  std::memcpy(header.data() + 12, "fmt ", 4);
  WriteLE32(header, 16, 16);
  WriteLE16(header, 20, 1);
  WriteLE16(header, 22, 2);
  WriteLE32(header, 24, 44100);
  WriteLE32(header, 28, 176400);
  WriteLE16(header, 32, 4);
  WriteLE16(header, 34, 16);
  std::memcpy(header.data() + 36, "data", 4);
  WriteLE32(header, 40, 4000);
  return header;
}

static void test_parses_pcm_16bit_stereo_header() {
  const auto header = MakeStereo16BitHeader();
  WavInfo info{};
  const char* error = nullptr;

  const bool ok = ParseWavHeader(header.data(), header.size(), info, error);

  assert(ok);
  assert(error == nullptr);
  assert(info.audioFormat == 1);
  assert(info.channels == 2);
  assert(info.sampleRate == 44100);
  assert(info.bitsPerSample == 16);
  assert(info.dataOffset == 44);
  assert(info.dataSize == 4000);
}

int main() {
  test_parses_pcm_16bit_stereo_header();
  return 0;
}
```

- [ ] **Step 2: Run the test to verify it fails**

Run:

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp' 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp' -o 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
```

Expected: FAIL because `WavFile.h` / `WavFile.cpp` and `ParseWavHeader(...)` do not exist yet.

- [ ] **Step 3: Write the minimal implementation**

`WavFile.h`

```cpp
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
```

`WavFile.cpp`

```cpp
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

    if (nextChunkOffset > length) {
      errorMessage = "Incomplete WAV chunk in header buffer";
      return false;
    }

    if (memcmp(chunk, "fmt ", 4) == 0) {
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
```

- [ ] **Step 4: Run the test to verify it passes**

Run:

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp' 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp' -o 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
```

Expected: PASS with no output and exit code `0`.

- [ ] **Step 5: Commit**

```powershell
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' add WavFile.h WavFile.cpp host_tests/wav_header_test.cpp
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' commit -m "test: add WAV header parser"
```

### Task 2: Validate WAV Formats and Convert PCM to I2S-Friendly Stereo

**Files:**
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.h`
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp`
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp`

- [ ] **Step 1: Extend the test with unsupported-format and conversion coverage**

Append these tests to `host_tests\wav_header_test.cpp`:

```cpp
static void test_rejects_non_pcm_format() {
  auto header = MakeStereo16BitHeader();
  WriteLE16(header, 20, 3);

  WavInfo info{};
  const char* error = nullptr;
  assert(ParseWavHeader(header.data(), header.size(), info, error));
  assert(!ValidateWavFormat(info, error));
  assert(error != nullptr);
}

static void test_converts_8bit_mono_to_stereo_16bit() {
  WavInfo info{};
  info.audioFormat = 1;
  info.channels = 1;
  info.sampleRate = 8000;
  info.bitsPerSample = 8;

  const uint8_t input[] = {0, 128, 255};
  int16_t output[6] = {};

  const size_t samplesWritten = ConvertPcmChunkToStereo16(input, sizeof(input), info, output, 6);

  assert(samplesWritten == 6);
  assert(output[0] == -32768);
  assert(output[1] == -32768);
  assert(output[2] == 0);
  assert(output[3] == 0);
  assert(output[4] == 32512);
  assert(output[5] == 32512);
}

static void test_keeps_16bit_stereo_sample_values() {
  WavInfo info{};
  info.audioFormat = 1;
  info.channels = 2;
  info.sampleRate = 16000;
  info.bitsPerSample = 16;

  const uint8_t input[] = {0x18, 0xFC, 0xE8, 0x03};
  int16_t output[2] = {};

  const size_t samplesWritten = ConvertPcmChunkToStereo16(input, sizeof(input), info, output, 2);

  assert(samplesWritten == 2);
  assert(output[0] == -1000);
  assert(output[1] == 1000);
}

int main() {
  test_parses_pcm_16bit_stereo_header();
  test_rejects_non_pcm_format();
  test_converts_8bit_mono_to_stereo_16bit();
  test_keeps_16bit_stereo_sample_values();
  return 0;
}
```

- [ ] **Step 2: Run the test to verify it fails**

Run:

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp' 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp' -o 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
```

Expected: FAIL on the new assertions because `ValidateWavFormat(...)` and `ConvertPcmChunkToStereo16(...)` are only declared, not implemented.

- [ ] **Step 3: Write the minimal implementation**

Update `WavFile.cpp` with the missing functions:

```cpp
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
        if (inIndex + 1 > inputLength) break;
        left = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
        right = left;
      } else {
        if (inIndex + 2 > inputLength) break;
        left = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
        right = static_cast<int16_t>((static_cast<int>(input[inIndex++]) - 128) << 8);
      }
    } else {
      if (info.channels == 1) {
        if (inIndex + 2 > inputLength) break;
        left = static_cast<int16_t>(ReadLE16(input + inIndex));
        inIndex += 2;
        right = left;
      } else {
        if (inIndex + 4 > inputLength) break;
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
```

- [ ] **Step 4: Run the test to verify it passes**

Run:

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.cpp' 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\WavFile.cpp' -o 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\host_tests\wav_header_test.exe'
```

Expected: PASS with no output and exit code `0`.

- [ ] **Step 5: Commit**

```powershell
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' add WavFile.h WavFile.cpp host_tests/wav_header_test.cpp
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' commit -m "feat: validate WAV formats and PCM conversion"
```

### Task 3: Integrate LittleFS Playback, Looping, and ESP32-S3 I2S Output

**Files:**
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\esp32_I2S_player.ino`
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\I2S.h`
- Modify: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\I2S.cpp`
- Create: `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\data\README.txt`

- [ ] **Step 1: Write the failing integration build target**

Replace `esp32_I2S_player.ino` with this target behavior first:

```cpp
#include "I2S.h"
#include "WavFile.h"

#include <LittleFS.h>

namespace {

constexpr char kAudioPath[] = "/sound.wav";
constexpr size_t kHeaderBufferSize = 512;
constexpr size_t kReadBufferSize = 512;
constexpr size_t kOutputCapacitySamples = 1024;

File gAudioFile;
WavInfo gWavInfo{};
bool gPlaybackReady = false;

uint8_t gReadBuffer[kReadBufferSize];
int16_t gOutputBuffer[kOutputCapacitySamples];

bool StartPlayback() {
  if (!LittleFS.begin(false)) {
    Serial.println("LittleFS mount failed");
    return false;
  }

  gAudioFile = LittleFS.open(kAudioPath, "r");
  if (!gAudioFile) {
    Serial.println("Failed to open /sound.wav");
    return false;
  }

  uint8_t headerBuffer[kHeaderBufferSize];
  const size_t headerBytes = gAudioFile.read(headerBuffer, sizeof(headerBuffer));
  const char* error = nullptr;

  if (!ParseWavHeader(headerBuffer, headerBytes, gWavInfo, error)) {
    Serial.printf("WAV parse failed: %s\n", error);
    return false;
  }

  if (!ValidateWavFormat(gWavInfo, error)) {
    Serial.printf("Unsupported WAV: %s\n", error);
    Serial.printf("format=%u channels=%u sampleRate=%lu bits=%u\n",
                  gWavInfo.audioFormat,
                  gWavInfo.channels,
                  static_cast<unsigned long>(gWavInfo.sampleRate),
                  gWavInfo.bitsPerSample);
    return false;
  }

  if (!gAudioFile.seek(gWavInfo.dataOffset)) {
    Serial.println("Failed to seek to WAV data");
    return false;
  }

  if (!I2S_Init(gWavInfo.sampleRate)) {
    Serial.println("I2S init failed");
    return false;
  }

  return true;
}

void PumpAudio() {
  size_t bytesRead = gAudioFile.read(gReadBuffer, sizeof(gReadBuffer));
  if (bytesRead == 0) {
    gAudioFile.seek(gWavInfo.dataOffset);
    return;
  }

  const size_t samplesWritten = ConvertPcmChunkToStereo16(
      gReadBuffer,
      bytesRead,
      gWavInfo,
      gOutputBuffer,
      kOutputCapacitySamples);

  if (samplesWritten > 0) {
    I2S_Write(reinterpret_cast<const uint8_t*>(gOutputBuffer),
              samplesWritten * sizeof(int16_t));
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  gPlaybackReady = StartPlayback();
  if (gPlaybackReady) {
    Serial.println("Loop playback started");
  }
}

void loop() {
  if (!gPlaybackReady) {
    delay(1000);
    return;
  }

  PumpAudio();
}
```

- [ ] **Step 2: Verify the integration build fails before the I2S wrapper is updated**

Run: Arduino IDE 2.x `Sketch > Verify` with board set to `ESP32S3 Dev Module`.

Expected: FAIL with an API mismatch around `I2S_Init(gWavInfo.sampleRate)` / `I2S_Write(...)`, because the old wrapper still exposes the fixed-pin, no-argument version.

- [ ] **Step 3: Write the minimal I2S and filesystem integration**

Update `I2S.h`:

```cpp
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s.h"
#include "esp_system.h"

#define PIN_I2S_BCLK 13
#define PIN_I2S_LRC 14
#define PIN_I2S_DOUT 12

bool I2S_Init(uint32_t sampleRate);
size_t I2S_Write(const uint8_t* data, size_t numBytes);
```

Update `I2S.cpp`:

```cpp
#include "I2S.h"

namespace {
constexpr i2s_port_t kI2SPort = I2S_NUM_0;
}

bool I2S_Init(uint32_t sampleRate) {
  i2s_driver_uninstall(kI2SPort);

  const i2s_config_t i2sConfig = {
    .mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = static_cast<int>(sampleRate),
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = static_cast<i2s_comm_format_t>(I2S_COMM_FORMAT_I2S | I2S_COMM_FORMAT_I2S_MSB),
    .intr_alloc_flags = 0,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  const i2s_pin_config_t pinConfig = {
    .bck_io_num = PIN_I2S_BCLK,
    .ws_io_num = PIN_I2S_LRC,
    .data_out_num = PIN_I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  if (i2s_driver_install(kI2SPort, &i2sConfig, 0, nullptr) != ESP_OK) {
    return false;
  }

  if (i2s_set_pin(kI2SPort, &pinConfig) != ESP_OK) {
    return false;
  }

  if (i2s_zero_dma_buffer(kI2SPort) != ESP_OK) {
    return false;
  }

  return i2s_set_clk(kI2SPort, sampleRate, I2S_BITS_PER_SAMPLE_16BIT, I2S_CHANNEL_STEREO) == ESP_OK;
}

size_t I2S_Write(const uint8_t* data, size_t numBytes) {
  size_t bytesWritten = 0;
  if (i2s_write(kI2SPort, data, numBytes, &bytesWritten, portMAX_DELAY) != ESP_OK) {
    return 0;
  }

  return bytesWritten;
}
```

Create `data\README.txt`:

```text
Place a PCM WAV file here named sound.wav before uploading LittleFS.
Supported input formats:
- PCM
- 8-bit or 16-bit
- mono or stereo
```

- [ ] **Step 4: Verify the build passes**

Run: Arduino IDE 2.x `Sketch > Verify` again with board `ESP32S3 Dev Module`.

Expected: PASS with no compile errors.

- [ ] **Step 5: Run the hardware verification**

1. Put the target file at `C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player\data\sound.wav`.
2. Upload the LittleFS image from the IDE plugin/tooling you already use for ESP32 filesystem uploads.
3. Flash the sketch to the ESP32-S3 board.
4. Open Serial Monitor at `115200`.

Expected serial flow:

```text
Loop playback started
```

Expected device behavior:
- MAX98357 receives `LRC=GPIO14`, `BCLK=GPIO13`, `DIN=GPIO12`
- audio starts automatically after boot
- playback loops continuously at EOF
- invalid WAV files print a readable error instead of loud garbage

- [ ] **Step 6: Commit**

```powershell
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' add esp32_I2S_player.ino I2S.h I2S.cpp WavFile.h WavFile.cpp host_tests/wav_header_test.cpp data/README.txt
git -C 'C:\Users\Vergil\Desktop\MAX98357_TEST\esp32_MusicPlayer-master\esp32_I2S_player' commit -m "feat: play looping WAV from LittleFS on ESP32-S3"
```

## Self-Review

- Spec coverage: the plan covers `LittleFS`, fixed `/sound.wav`, automatic looping, ESP32-S3 pin remap, WAV validation, serial error messages, and hardware verification.
- Placeholder scan: no unfinished placeholder markers remain.
- Type consistency: `WavInfo`, `ParseWavHeader(...)`, `ValidateWavFormat(...)`, `ConvertPcmChunkToStereo16(...)`, `I2S_Init(uint32_t)`, and `I2S_Write(...)` are used consistently across tasks.
