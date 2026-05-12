#include "GpsNmea.h"
#include "I2S.h"
#include "WavFile.h"

#include <FS.h>
#include <HardwareSerial.h>
#include <LittleFS.h>

namespace {

constexpr char kAudioPath[] = "/sound.wav";
constexpr size_t kHeaderBufferSize = 512;
constexpr size_t kReadBufferSize = 512;
constexpr size_t kOutputCapacitySamples = 1024;
constexpr uint32_t kGpsBaudRate = 115200;
constexpr int kGpsRxPin = 18;   // Connect GPS TX to this pin.
constexpr int kGpsTxPin = 17;   // Connect GPS RX to this pin if you want to send commands later.
constexpr size_t kGpsSentenceCapacity = 128;

File gAudioFile;
WavInfo gWavInfo{};
bool gPlaybackReady = false;
HardwareSerial gGpsSerial(1);
GpsFix gGpsFix{};

uint8_t gHeaderBuffer[kHeaderBufferSize];
uint8_t gReadBuffer[kReadBufferSize];
int16_t gOutputBuffer[kOutputCapacitySamples];
char gGpsSentence[kGpsSentenceCapacity] = {};
size_t gGpsSentenceLength = 0;

void PrintGpsFix(const GpsFix& fix) {
  Serial.printf("gps status:%s\r\n", fix.valid ? "A" : fix.status);
  Serial.printf("latitude:%.6f\r\n", fix.latitudeDegrees);
  Serial.printf("longitude:%.6f\r\n", fix.longitudeDegrees);
  Serial.printf("speed(knots):%s\r\n", fix.speedKnots);
  Serial.printf("course:%s\r\n", fix.courseDegrees);

  if (strlen(fix.utcTime) >= 6) {
    Serial.printf("time %c%c:%c%c:%c%c\r\n",
                  fix.utcTime[0],
                  fix.utcTime[1],
                  fix.utcTime[2],
                  fix.utcTime[3],
                  fix.utcTime[4],
                  fix.utcTime[5]);
  }

  if (strlen(fix.date) >= 6) {
    Serial.printf("date %c%c-%c%c-%c%c\r\n",
                  fix.date[4],
                  fix.date[5],
                  fix.date[2],
                  fix.date[3],
                  fix.date[0],
                  fix.date[1]);
  }
}

void StartGps() {
  gGpsSerial.begin(kGpsBaudRate, SERIAL_8N1, kGpsRxPin, kGpsTxPin);
  Serial.printf("GPS serial started at %lu baud on RX=%d TX=%d\r\n",
                static_cast<unsigned long>(kGpsBaudRate),
                kGpsRxPin,
                kGpsTxPin);
}

void StopPlayback() {
  if (gAudioFile) {
    gAudioFile.close();
  }
  gPlaybackReady = false;
}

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

  const size_t headerBytes = gAudioFile.read(gHeaderBuffer, sizeof(gHeaderBuffer));
  const char* error = nullptr;

  if (!ParseWavHeader(gHeaderBuffer, headerBytes, gWavInfo, error)) {
    Serial.printf("WAV parse failed: %s\n", error);
    StopPlayback();
    return false;
  }

  if (!ValidateWavFormat(gWavInfo, error)) {
    Serial.printf("Unsupported WAV: %s\n", error);
    Serial.printf("format=%u channels=%u sampleRate=%lu bits=%u\n",
                  gWavInfo.audioFormat,
                  gWavInfo.channels,
                  static_cast<unsigned long>(gWavInfo.sampleRate),
                  gWavInfo.bitsPerSample);
    StopPlayback();
    return false;
  }

  if (!gAudioFile.seek(gWavInfo.dataOffset)) {
    Serial.println("Failed to seek to WAV data");
    StopPlayback();
    return false;
  }

  if (!I2S_Init(gWavInfo.sampleRate)) {
    Serial.println("I2S init failed");
    StopPlayback();
    return false;
  }

  return true;
}

void PumpAudio() {
  const size_t bytesRead = gAudioFile.read(gReadBuffer, sizeof(gReadBuffer));
  if (bytesRead == 0) {
    if (!gAudioFile.seek(gWavInfo.dataOffset)) {
      Serial.println("Loop seek failed");
      StopPlayback();
    }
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

void PollGps() {
  while (gGpsSerial.available() > 0) {
    const char received = static_cast<char>(gGpsSerial.read());

    if (received == '$') {
      gGpsSentenceLength = 0;
    }

    if (gGpsSentenceLength + 1 < kGpsSentenceCapacity) {
      gGpsSentence[gGpsSentenceLength++] = received;
      gGpsSentence[gGpsSentenceLength] = '\0';
    } else {
      gGpsSentenceLength = 0;
      gGpsSentence[0] = '\0';
      continue;
    }

    if (received == '\n') {
      GpsFix parsedFix{};
      if (ParseRmcSentence(gGpsSentence, parsedFix)) {
        gGpsFix = parsedFix;
        PrintGpsFix(gGpsFix);
      }

      gGpsSentenceLength = 0;
      gGpsSentence[0] = '\0';
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  StartGps();
  gPlaybackReady = StartPlayback();
  if (gPlaybackReady) {
    Serial.println("Loop playback started");
  } else {
    Serial.println("Audio playback unavailable, GPS polling still active");
  }
}

void loop() {
  PollGps();

  if (gPlaybackReady) {
    PumpAudio();
  } else {
    delay(5);
  }
}
