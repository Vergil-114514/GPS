#include <cassert>
#include <cmath>
#include <cstring>

#include "../GpsNmea.h"

static void test_parses_valid_gnrmc_sentence() {
  const char sentence[] =
      "$GNRMC,092204.999,A,4250.5589,N,08339.4335,W,0.13,309.62,120598,,,A*6C\r\n";

  GpsFix fix{};
  const bool ok = ParseRmcSentence(sentence, fix);

  assert(ok);
  assert(fix.parsed);
  assert(fix.valid);
  assert(std::strcmp(fix.utcTime, "092204.999") == 0);
  assert(std::strcmp(fix.latitudeRaw, "4250.5589") == 0);
  assert(std::strcmp(fix.longitudeRaw, "08339.4335") == 0);
  assert(std::fabs(fix.latitudeDegrees - 42.8426483333) < 1e-6);
  assert(std::fabs(fix.longitudeDegrees - (-83.657225)) < 1e-6);
}

static void test_rejects_non_rmc_sentence() {
  const char sentence[] = "$GNGGA,092204.999,4250.5589,N,08339.4335,W,1,08,1.0,0.0,M,0.0,M,,*47\r\n";

  GpsFix fix{};
  const bool ok = ParseRmcSentence(sentence, fix);

  assert(!ok);
  assert(!fix.parsed);
}

int main() {
  test_parses_valid_gnrmc_sentence();
  test_rejects_non_rmc_sentence();
  return 0;
}
