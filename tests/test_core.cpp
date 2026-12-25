#include <cstdio>
#include <cstdlib>
#include "../core/smart_helmet_core.h"
#include "../sim/traces.h"
using namespace sh;
static int failed = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { failed++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Result { Stage last; Reason reason; bool alertSent; Severity sev; uint32_t alertAt; bool sawPrompt; };
static Result run(sim::Scenario sc, bool strap, bool respond_after_prompt, float speed = 40) {
  CrashDetector d; auto tr = sim::makeTrace(sc);
  Result r{Stage::Idle, Reason::None, false, Severity::Standard, 0, false};
  uint32_t t = 0; bool seenDismissed = false;
  for (auto& s : tr) {
    CrashOutput o = d.update(s, speed, strap, respond_after_prompt && r.sawPrompt, t);
    if (o.buzzer) r.sawPrompt = true;
    if (o.stage == Stage::Dismissed || o.stage == Stage::Cancelled) { r.last = o.stage; r.reason = o.reason; seenDismissed = true; }
    if (o.sendAlert) { r.alertSent = true; r.sev = o.severity; r.alertAt = t; r.last = Stage::Alert; }
    t += 10;
  }
  if (!seenDismissed && !r.alertSent) r.last = Stage::Idle;
  return r;
}

int main() {
  // Interlock
  CHECK(wearVerified(true, true)); CHECK(!wearVerified(true, false));
  CHECK(!wearVerified(false, true)); CHECK(!wearVerified(false, false));

  // Crash scenarios
  Result r = run(sim::Scenario::PotholeSmall, true, false);
  CHECK(r.last == Stage::Idle && !r.alertSent);                        // never triggers
  r = run(sim::Scenario::PotholeBig, true, false);
  CHECK(r.last == Stage::Dismissed && r.reason == Reason::NoRotation && !r.alertSent);
  r = run(sim::Scenario::HelmetDropped, true, false);
  CHECK(r.last == Stage::Dismissed && r.reason == Reason::NoRotation && !r.alertSent);
  r = run(sim::Scenario::TumbleFlat, true, false);
  CHECK(r.last == Stage::Dismissed && r.reason == Reason::NotFallPosture && !r.alertSent);
  r = run(sim::Scenario::Stumble, true, false);
  CHECK(r.last == Stage::Dismissed && r.reason == Reason::StillMoving && !r.alertSent);
  r = run(sim::Scenario::RealCrash, true, false);
  CHECK(r.alertSent && r.sev == Severity::Standard && r.sawPrompt);
  CHECK(r.alertAt > 20000 && r.alertAt < 30000);                       // about 20 s after the prompt
  r = run(sim::Scenario::RealCrash, false, false);
  CHECK(r.alertSent && r.sev == Severity::High);                       // strap open at impact
  r = run(sim::Scenario::RealCrash, true, true);
  CHECK(!r.alertSent && r.last == Stage::Cancelled);                   // rider responded
  // adaptive limit: same 4.5 g pothole triggers when parked (limit 4.0 g), not at 40 km/h
  CHECK(run(sim::Scenario::PotholeSmall, true, false, 0).last == Stage::Dismissed);
  CHECK(run(sim::Scenario::PotholeSmall, true, false, 40).last == Stage::Idle);

  // Bike controller
  BikeController b;
  BikeOutput o = b.tick(0, false);
  CHECK(!o.relayClosed);                                               // no message: blocked
  b.onWearMessage(false, 100); CHECK(!b.tick(120, false).relayClosed); // not worn: blocked
  b.onWearMessage(true, 200);  CHECK(b.tick(210, false).relayClosed);  // worn: enabled
  CHECK(!b.tick(2000, false).relayClosed);                             // link lost while parked: blocked
  b.onWearMessage(true, 3000); CHECK(b.tick(3010, true).relayClosed);  // engine running
  o = b.tick(6000, true);                                              // link lost while riding
  CHECK(o.relayClosed && o.warn);                                      // fail-safe: warn, keep power
  b.onWearMessage(false, 6100); o = b.tick(6110, true);
  CHECK(o.relayClosed && o.warn);                                      // strap opened while riding
  // Replay protection
  CHECK(counterFresh(10, 11)); CHECK(!counterFresh(10, 10)); CHECK(!counterFresh(10, 5));

  std::printf("%d checks, %d failed\n", total, failed);
  return failed ? 1 : 0;
}
