#include "GpsNmea.h"

#include <stdlib.h>
#include <string.h>

namespace {

bool HasRmcPrefix(const char* sentence) {
  if (sentence == nullptr || sentence[0] != '$') {
    return false;
  }

  const size_t length = strlen(sentence);
  return length >= 6 && sentence[3] == 'R' && sentence[4] == 'M' && sentence[5] == 'C';
}

bool ReadNextField(const char*& cursor, char* destination, size_t destinationSize) {
  if (cursor == nullptr || destinationSize == 0) {
    return false;
  }

  size_t length = 0;
  while (cursor[length] != '\0' && cursor[length] != ',' && cursor[length] != '*' &&
         cursor[length] != '\r' && cursor[length] != '\n') {
    ++length;
  }

  const size_t copyLength = (length < destinationSize - 1) ? length : (destinationSize - 1);
  memcpy(destination, cursor, copyLength);
  destination[copyLength] = '\0';

  cursor += length;
  if (*cursor == ',') {
    ++cursor;
  }

  return true;
}

}  // namespace

bool ParseRmcSentence(const char* sentence, GpsFix& fix) {
  fix = {};

  if (!HasRmcPrefix(sentence)) {
    return false;
  }

  const char* cursor = strchr(sentence, ',');
  if (cursor == nullptr) {
    return false;
  }
  ++cursor;

  ReadNextField(cursor, fix.utcTime, sizeof(fix.utcTime));
  ReadNextField(cursor, fix.status, sizeof(fix.status));
  ReadNextField(cursor, fix.latitudeRaw, sizeof(fix.latitudeRaw));
  ReadNextField(cursor, fix.latitudeHemisphere, sizeof(fix.latitudeHemisphere));
  ReadNextField(cursor, fix.longitudeRaw, sizeof(fix.longitudeRaw));
  ReadNextField(cursor, fix.longitudeHemisphere, sizeof(fix.longitudeHemisphere));
  ReadNextField(cursor, fix.speedKnots, sizeof(fix.speedKnots));
  ReadNextField(cursor, fix.courseDegrees, sizeof(fix.courseDegrees));
  ReadNextField(cursor, fix.date, sizeof(fix.date));

  if (fix.utcTime[0] == '\0' || fix.latitudeRaw[0] == '\0' || fix.longitudeRaw[0] == '\0') {
    return false;
  }

  fix.latitudeDegrees = ConvertNmeaCoordinate(fix.latitudeRaw, fix.latitudeHemisphere);
  fix.longitudeDegrees = ConvertNmeaCoordinate(fix.longitudeRaw, fix.longitudeHemisphere);
  fix.valid = (fix.status[0] == 'A');
  fix.parsed = true;
  return true;
}

double ConvertNmeaCoordinate(const char* rawCoordinate, const char* hemisphere) {
  if (rawCoordinate == nullptr || rawCoordinate[0] == '\0') {
    return 0.0;
  }

  const char* decimalPoint = strchr(rawCoordinate, '.');
  const size_t integerDigits = (decimalPoint == nullptr) ? strlen(rawCoordinate)
                                                          : static_cast<size_t>(decimalPoint - rawCoordinate);
  if (integerDigits < 3) {
    return 0.0;
  }

  const size_t degreeDigits = integerDigits - 2;

  char degreeBuffer[8] = {};
  strncpy(degreeBuffer, rawCoordinate, degreeDigits);
  const double degrees = strtod(degreeBuffer, nullptr);

  const double coordinate = strtod(rawCoordinate + degreeDigits, nullptr);
  const double minutes = coordinate;
  double decimalDegrees = degrees + minutes / 60.0;

  if (hemisphere != nullptr && (hemisphere[0] == 'S' || hemisphere[0] == 'W')) {
    decimalDegrees = -decimalDegrees;
  }

  return decimalDegrees;
}
