// Synthetic 100 Hz IMU traces for the scenarios (used by tests and the demo).
#pragma once
#include <vector>
#include "../core/smart_helmet_core.h"

namespace sim {
enum class Scenario { PotholeSmall, PotholeBig, HelmetDropped, TumbleFlat, Stumble, RealCrash };

inline const char* name(Scenario s) {
  switch (s) {
    case Scenario::PotholeSmall: return "Small pothole (below limit)";
    case Scenario::PotholeBig: return "Big pothole (above limit, no rotation)";
    case Scenario::HelmetDropped: return "Helmet dropped (impact, weak rotation)";
    case Scenario::TumbleFlat: return "Tumble that ends upright";
    case Scenario::Stumble: return "Stumble, rider keeps riding";
    case Scenario::RealCrash: return "Real crash, rider lying still";
  }
  return "";
}

struct Rng { uint32_t s = 12345; float next() { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xFFFF) / 65535.0f * 2.0f - 1.0f; } };

// total_ms of data, impact at 2.0 s
inline std::vector<sh::Sample> makeTrace(Scenario sc, int total_ms = 35000) {
  std::vector<sh::Sample> v; Rng r;
  for (int t = 0; t < total_ms; t += 10) {
    sh::Sample s{{0, 0, 1}, {0, 0, 0}};
    float riding_noise = 0.05f, gyro_noise = 3.0f;
    bool after = t >= 2000;
    if (sc == Scenario::Stumble && after) { riding_noise = 0.4f; gyro_noise = 30.0f; }
    s.accel_g = {riding_noise * r.next(), riding_noise * r.next(), 1.0f + riding_noise * r.next()};
    s.gyro_dps = {gyro_noise * r.next(), gyro_noise * r.next(), gyro_noise * r.next()};
    int dt = t - 2000;
    switch (sc) {
      case Scenario::PotholeSmall: if (dt >= 0 && dt < 20) s.accel_g.z += 3.5f; break;           // 4.5 g
      case Scenario::PotholeBig:   if (dt >= 0 && dt < 20) { s.accel_g.z += 5.0f; s.gyro_dps.x = 20; } break;  // 6 g
      case Scenario::HelmetDropped: if (dt >= 0 && dt < 30) { s.accel_g.z += 8.0f; s.gyro_dps.x = 80; } break;
      case Scenario::TumbleFlat:
        if (dt >= 0 && dt < 30) s.accel_g.z += 8.0f;
        if (dt >= 0 && dt < 300) s.gyro_dps.x = 300;
        break;
      case Scenario::Stumble:
        if (dt >= 0 && dt < 30) s.accel_g.z += 8.0f;
        if (dt >= 0 && dt < 300) s.gyro_dps.x = 250;
        break;
      case Scenario::RealCrash:
        if (dt >= 0 && dt < 30) s.accel_g = {0, 9.0f, 1.0f};
        if (dt >= 0 && dt < 300) s.gyro_dps.x = 300;
        if (dt >= 300) s.accel_g = {1.0f, 0.02f * r.next(), 0.02f * r.next()};   // lying on its side
        break;
    }
    v.push_back(s);
  }
  return v;
}
}  // namespace sim
