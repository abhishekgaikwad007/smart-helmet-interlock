// Smart Helmet: portable decision logic (no Arduino dependencies).
// Used by the ESP32 firmware and by the host-side tests and demo.
#pragma once
#include <cmath>
#include <cstdint>

namespace sh {

struct Vec3 { float x, y, z; };
inline float norm(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
inline float angleDeg(const Vec3& a, const Vec3& b) {
  float na = norm(a), nb = norm(b);
  if (na < 1e-6f || nb < 1e-6f) return 0.0f;
  float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (na * nb);
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return std::acos(c) * 57.29578f;
}

struct Sample { Vec3 accel_g; Vec3 gyro_dps; };   // accel in g, gyro in deg/s

// ---- Stage 1 of the system: wear verification (sensors 104 and 106) ----
inline bool wearVerified(bool head_present, bool strap_fastened) {
  return head_present && strap_fastened;
}

// ---- Stage 2: multi-stage crash confirmation (claims 1d, 2 to 6) ----
enum class Stage : uint8_t { Idle, Collect, WaitStill, AwaitResponse, Alert, Cancelled, Dismissed };
enum class Reason : uint8_t { None, NoRotation, NotFallPosture, StillMoving };
enum class Severity : uint8_t { Standard, High };   // High = strap open at impact

struct CrashConfig {
  float base_g = 4.0f;            // impact limit at 0 km/h
  float g_per_kmph = 0.025f;      // adaptive: limit rises with speed
  float rot_dps = 120.0f;         // rotation burst needed for a fall
  float tilt_deg = 60.0f;         // final posture change needed
  uint32_t collect_ms = 500;      // window after impact to measure rotation
  uint32_t still_ms = 2000;       // how long motion must stay quiet
  uint32_t still_timeout_ms = 10000;  // give up waiting for stillness
  uint32_t response_ms = 20000;   // rider response window (15 to 30 s)
  float still_gyro_dps = 15.0f;
  float still_accel_dev_g = 0.25f;
};

struct CrashOutput {
  Stage stage;
  Reason reason;
  bool buzzer;       // prompt the rider (112)
  bool sendAlert;    // true for exactly one call: send SMS now
  Severity severity;
  float peak_g;
};

class CrashDetector {
 public:
  explicit CrashDetector(const CrashConfig& c = CrashConfig()) : cfg_(c) { reset(); }

  void reset() {
    stage_ = Stage::Idle; reason_ = Reason::None; sev_ = Severity::Standard;
    gref_ = Vec3{0, 0, 1}; peak_ = 0; maxGyro_ = 0; stillOk_ = false;
    tImp_ = tPrompt_ = stillSince_ = 0; strapAtImpact_ = true;
  }

  float limitFor(float speed_kmph) const { return cfg_.base_g + cfg_.g_per_kmph * speed_kmph; }

  CrashOutput update(const Sample& s, float speed_kmph, bool strap_fastened,
                     bool response_pressed, uint32_t now_ms) {
    if (stage_ == Stage::Dismissed || stage_ == Stage::Cancelled) stage_ = Stage::Idle;
    const float a = norm(s.accel_g), g = norm(s.gyro_dps);
    bool send = false;

    switch (stage_) {
      case Stage::Idle:
        if (a >= 0.8f && a <= 1.2f) {   // track the gravity direction while riding
          gref_.x += 0.02f * (s.accel_g.x - gref_.x);
          gref_.y += 0.02f * (s.accel_g.y - gref_.y);
          gref_.z += 0.02f * (s.accel_g.z - gref_.z);
        }
        if (a > limitFor(speed_kmph)) {            // check 1: impact
          stage_ = Stage::Collect; tImp_ = now_ms; peak_ = a; maxGyro_ = g;
          strapAtImpact_ = strap_fastened; reason_ = Reason::None;
        }
        break;

      case Stage::Collect:
        if (a > peak_) peak_ = a;
        if (g > maxGyro_) maxGyro_ = g;
        if (now_ms - tImp_ >= cfg_.collect_ms) {
          if (maxGyro_ >= cfg_.rot_dps) { stage_ = Stage::WaitStill; stillOk_ = false; }
          else { stage_ = Stage::Dismissed; reason_ = Reason::NoRotation; }   // check 2 failed
        }
        break;

      case Stage::WaitStill: {
        bool quiet = g < cfg_.still_gyro_dps && std::fabs(a - 1.0f) < cfg_.still_accel_dev_g;
        if (quiet) {
          if (!stillOk_) { stillOk_ = true; stillSince_ = now_ms; }
          if (now_ms - stillSince_ >= cfg_.still_ms) {            // check 3: stillness
            if (angleDeg(gref_, s.accel_g) >= cfg_.tilt_deg) {    // check 2: fall posture
              stage_ = Stage::AwaitResponse; tPrompt_ = now_ms;
            } else { stage_ = Stage::Dismissed; reason_ = Reason::NotFallPosture; }
          }
        } else stillOk_ = false;
        if (stage_ == Stage::WaitStill && now_ms - tImp_ >= cfg_.still_timeout_ms) {
          stage_ = Stage::Dismissed; reason_ = Reason::StillMoving;
        }
        break;
      }

      case Stage::AwaitResponse:                                  // check 4: rider response
        if (response_pressed) stage_ = Stage::Cancelled;
        else if (now_ms - tPrompt_ >= cfg_.response_ms) {
          stage_ = Stage::Alert; send = true;
          sev_ = strapAtImpact_ ? Severity::Standard : Severity::High;
        }
        break;

      case Stage::Alert: break;   // stays here until reset()
      case Stage::Cancelled:
      case Stage::Dismissed: break;   // cleared at the top of the next call
    }
    return CrashOutput{stage_, reason_, stage_ == Stage::AwaitResponse, send, sev_, peak_};
  }

 private:
  CrashConfig cfg_;
  Stage stage_; Reason reason_; Severity sev_;
  Vec3 gref_;
  float peak_, maxGyro_;
  bool stillOk_, strapAtImpact_;
  uint32_t tImp_, tPrompt_, stillSince_;
};

// ---- Bike side: relay (204) and fail-safe behaviour (claims 1c, 7) ----
struct BikeOutput { bool relayClosed; bool warn; };

class BikeController {
 public:
  explicit BikeController(uint32_t timeout_ms = 1500) : timeout_(timeout_ms) {}
  void onWearMessage(bool wear_ok, uint32_t now_ms) { have_ = true; last_ = now_ms; wearOk_ = wear_ok; }
  BikeOutput tick(uint32_t now_ms, bool engine_running) {
    bool fresh = have_ && (now_ms - last_) <= timeout_;
    bool allowed = fresh && wearOk_;
    bool warn = false;
    if (allowed) relay_ = true;
    else if (engine_running) warn = true;   // fail-safe: warn, do not cut power at speed
    else relay_ = false;                    // parked: block ignition
    return BikeOutput{relay_, warn};
  }
 private:
  uint32_t timeout_, last_ = 0;
  bool have_ = false, wearOk_ = false, relay_ = false;
};

// Replay protection for the wireless wear message (claim 8)
inline bool counterFresh(uint32_t last, uint32_t incoming) { return incoming > last; }

}  // namespace sh
