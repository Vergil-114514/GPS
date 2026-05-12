#pragma once

#include <stddef.h>

struct GpsFix {
  bool parsed = false;
  bool valid = false;
  char utcTime[16] = {};
  char status[4] = {};
  char latitudeRaw[16] = {};
  char latitudeHemisphere[4] = {};
  char longitudeRaw[16] = {};
  char longitudeHemisphere[4] = {};
  char speedKnots[16] = {};
  char courseDegrees[16] = {};
  char date[16] = {};
  double latitudeDegrees = 0.0;
  double longitudeDegrees = 0.0;
};

bool ParseRmcSentence(const char* sentence, GpsFix& fix);
double ConvertNmeaCoordinate(const char* rawCoordinate, const char* hemisphere);
