# ESP32-S3 WAV Player Design

**Goal**

Build a simple ESP32-S3 audio player that automatically loops a fixed WAV file stored in LittleFS, using an external MAX98357 connected over I2S.

**Target Hardware**

- MCU: ESP32-S3 core board
- Audio amp/DAC: MAX98357
- I2S pins:
  - `LRC / WS -> GPIO14`
  - `BCLK -> GPIO13`
  - `DIN -> GPIO12`

**User-Facing Behavior**

- The device mounts `LittleFS` during startup.
- The firmware opens `/sound.wav`.
- If the file is valid, playback starts automatically.
- When the file reaches the end, playback restarts from the beginning and continues looping.
- If the file cannot be opened or the WAV format is unsupported, the firmware prints a clear serial error and does not attempt playback.

**Audio File Requirements**

- File path is fixed as `/sound.wav`.
- File must be a standard PCM WAV file.
- Initial support target:
  - PCM format (`audioFormat == 1`)
  - `8-bit` or `16-bit`
  - `mono` or `stereo`
- Compressed or malformed WAV files are treated as unsupported.

**Implementation Approach**

The sketch keeps the original example's streaming model but replaces SD-card access with `LittleFS`. Instead of assuming a fixed 44-byte header and hardcoded sample rate, the firmware reads the WAV header, extracts the actual sample rate, bit depth, and channel count, then configures I2S to match the file before audio data is streamed.

This keeps the code small and reliable for the user's single-file playback scenario while removing the fragile assumption that every WAV file matches one fixed format.

**Code Structure**

- `esp32_I2S_player.ino`
  - Initialize serial output
  - Mount `LittleFS`
  - Open `/sound.wav`
  - Parse WAV header
  - Initialize I2S with parsed audio parameters
  - Continuously stream file data and loop at EOF
- `I2S.h`
  - Define ESP32-S3 I2S pin assignments
  - Expose an initialization function that accepts sample rate, bit depth, and channel count
  - Expose a write helper
- `I2S.cpp`
  - Configure the ESP32 I2S driver for TX output
  - Apply the user pin mapping
  - Set the clock based on the WAV file parameters
  - Write PCM buffers to the I2S peripheral

**Error Handling**

- If `LittleFS.begin()` fails, print an error and stop playback setup.
- If `/sound.wav` does not exist or cannot be opened, print an error and stop playback setup.
- If the WAV header does not contain the expected `RIFF`, `WAVE`, `fmt `, and `data` structure needed for PCM playback, print an error and stop playback setup.
- If the file uses an unsupported format, print the parsed values to the serial monitor to help the user convert the file.

**Testing Strategy**

- Verify the sketch compiles for an ESP32-S3 Arduino target.
- Manual runtime verification on hardware:
  - Confirm `LittleFS` mounts successfully.
  - Confirm `/sound.wav` is detected.
  - Confirm audio is audible on the MAX98357.
  - Confirm playback restarts automatically after EOF.
  - Confirm unsupported WAV files produce useful serial errors instead of noise.

**Usage Flow**

1. Create a `data` folder beside the sketch.
2. Put the desired loopable PCM WAV file in that folder as `sound.wav`.
3. Upload the filesystem image to the ESP32-S3.
4. Flash the sketch.
5. Power the board and listen for automatic looping playback.

**Out of Scope**

- Multiple file selection
- Runtime file switching over serial
- MP3/AAC/other compressed formats
- Playlist support
