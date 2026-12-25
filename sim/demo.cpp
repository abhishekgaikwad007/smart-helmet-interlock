#include <cstdio>
#include "../core/smart_helmet_core.h"
#include "traces.h"
using namespace sh;

static const char* stageName(Stage s) {
  switch (s) { case Stage::Idle: return "Idle"; case Stage::Collect: return "Collect";
    case Stage::WaitStill: return "WaitStill"; case Stage::AwaitResponse: return "AwaitResponse";
    case Stage::Alert: return "ALERT"; case Stage::Cancelled: return "Cancelled"; case Stage::Dismissed: return "Dismissed"; }
  return "";
}
static const char* reasonName(Reason r) {
  switch (r) { case Reason::NoRotation: return "no rotation burst, not a fall";
    case Reason::NotFallPosture: return "helmet ended upright, not a fall posture";
    case Reason::StillMoving: return "rider kept moving"; default: return ""; }
}

static void interlockDemo() {
  std::printf("=== Ignition interlock ===\n");
  BikeController bike; bool wear;
  struct Step { const char* what; bool head, strap; uint32_t t; bool engine; };
  Step steps[] = {
    {"Helmet off", false, false, 100, false}, {"Head in, strap open", true, false, 300, false},
    {"Head in, strap fastened", true, true, 500, false}, {"Riding (engine running)", true, true, 800, true},
    {"Strap opened while riding", true, false, 1000, true}};
  for (auto& s : steps) {
    wear = wearVerified(s.head, s.strap);
    bike.onWearMessage(wear, s.t);
    BikeOutput o = bike.tick(s.t + 10, s.engine);
    std::printf("%-28s relay=%-6s warn=%s\n", s.what, o.relayClosed ? "CLOSED" : "open", o.warn ? "yes (fail-safe, power kept)" : "no");
  }
  BikeOutput o = bike.tick(5000, true);
  std::printf("%-28s relay=%-6s warn=%s\n", "Link lost while riding", o.relayClosed ? "CLOSED" : "open", o.warn ? "yes (fail-safe, power kept)" : "no");
}

static void crashDemo(sim::Scenario sc, bool strap, bool respond) {
  std::printf("\n=== %s (strap %s%s) ===\n", sim::name(sc), strap ? "fastened" : "OPEN", respond ? ", rider responds" : "");
  CrashDetector d; auto tr = sim::makeTrace(sc);
  Stage prev = Stage::Idle; uint32_t t = 0; bool prompted = false, finished = false;
  for (auto& s : tr) {
    CrashOutput o = d.update(s, 40.0f, strap, respond && prompted, t);
    if (o.buzzer) prompted = true;
    if (o.stage != prev && o.stage != Stage::Idle) {
      std::printf("[%6.2f s] %s", t / 1000.0, stageName(o.stage));
      if (o.stage == Stage::Collect) std::printf("  (peak above %.1f g limit)", d.limitFor(40.0f));
      if (o.stage == Stage::Dismissed) std::printf("  -> %s", reasonName(o.reason));
      std::printf("\n"); if (o.stage == Stage::Dismissed || o.stage == Stage::Cancelled) finished = true;
    }
    if (o.sendAlert) std::printf("[%6.2f s] SMS sent: crash, severity %s, location <GPS>\n", t / 1000.0, o.severity == Severity::High ? "HIGH (strap open)" : "STANDARD");
    prev = o.stage; t += 10;
  }
  if (!finished && prev == Stage::Idle) std::printf("No event: below the adaptive limit, no alert.\n");
}

int main() {
  interlockDemo();
  crashDemo(sim::Scenario::PotholeSmall, true, false);
  crashDemo(sim::Scenario::PotholeBig, true, false);
  crashDemo(sim::Scenario::HelmetDropped, true, false);
  crashDemo(sim::Scenario::TumbleFlat, true, false);
  crashDemo(sim::Scenario::Stumble, true, false);
  crashDemo(sim::Scenario::RealCrash, true, true);
  crashDemo(sim::Scenario::RealCrash, false, false);
  return 0;
}
