# Smart Helmet with Ignition Interlock and Multi-Stage Crash Detection Alert

Source code for our patent proposal. A helmet that lets the bike start only when it is worn and strapped, and that confirms a crash with four checks before it sends an SMS with the GPS location.

Authors: Abhishek Sanjay Gaikwad, Prasad Annasaheb Nikam. Guide: Sonal Fatangare. Vishwakarma Institute of Technology, Pune.

## What works and what was tested

| Part | Status |
|---|---|
| Decision logic (`core/`): wear check, four-stage crash filter, fail-safe bike controller, replay protection | **Tested.** 25 automated checks pass on a normal computer (`make test`) |
| Scenario demo (`sim/`) with synthetic sensor data | **Runs** (`make demo`) |
| Browser simulator (`docs/simulator.html`) | Opens in any browser, no install |
| ESP32 firmware (`firmware/`) | **Written, not yet tested on hardware.** It calls the tested core. Wiring, libraries and thresholds need bench testing |

The thresholds (4 g base limit, 120 deg/s rotation, 60 deg tilt, 20 s response window) are example values to be tuned with real crash and ride data.

## How to run (no hardware needed)

```
make test    # runs the automated checks
make demo    # prints what happens in each scenario
```

You need `g++` and `make`. Then open `docs/simulator.html` in a browser for the interactive version.

## How it works

1. **Pre-ride interlock.** The helmet sends a signed "wear verified" message every 200 ms only when the head sensor and strap sensor both agree. The bike unit checks the signature and counter, then closes the relay. No valid message, no ignition.
2. **Crash confirmation** (in `CrashDetector`):
   1. Impact above an adaptive limit (`4.0 g + 0.025 g per km/h`).
   2. Rotation burst of at least 120 deg/s, and a final tilt of at least 60 deg from the riding posture.
   3. Stillness for 2 s.
   4. Buzzer and vibration prompt. If the rider presses the button within 20 s, the alert is cancelled.
3. **Alert.** SMS with a map link. Severity is HIGH if the strap was open at impact.
4. **Fail-safe.** If the link drops or the strap opens while the engine is running, the bike beeps a warning but does not cut power.

## Repository layout

```
core/smart_helmet_core.h   portable logic (tested)
sim/traces.h, sim/demo.cpp synthetic sensor data and the scenario demo
tests/test_core.cpp        automated checks
firmware/helmet/helmet.ino ESP32 helmet unit
firmware/bike/bike.ino     ESP32 bike unit
firmware/secrets.example.h shared key and phone number template
docs/wiring.md             wiring tables
docs/simulator.html        interactive browser simulator
```

## Building the firmware

1. Install the Arduino IDE and the ESP32 board package (Espressif).
2. Install the library **TinyGPSPlus**.
3. Copy `firmware/secrets.example.h` to `firmware/helmet/secrets.h` and `firmware/bike/secrets.h`. Use the same key in both and put the emergency number in the helmet copy.
4. Wire the boards using `docs/wiring.md`.
5. Upload `helmet.ino` to the helmet ESP32 and `bike.ino` to the bike ESP32.

The wireless link is ESP-NOW (2.4 GHz radio) with an HMAC-SHA256 signature and a counter. Bluetooth Low Energy could replace it without changing the core.

## Mapping to the patent

| Patent item | Code |
|---|---|
| Wear verification (104, 106) | `wearVerified()` |
| Relay and ignition (202 to 206), fail-safe | `BikeController` |
| Four-stage crash check | `CrashDetector` |
| Severity from strap status at impact | `Severity` in `CrashDetector` |
| Authenticated signal | HMAC and `counterFresh()` |

## Limitations

- Not tested on real hardware or in real crashes.
- No machine learning. Thresholds are fixed and rule-based.
- Phone SMS needs mobile coverage and a working SIM.
- Not a certified safety device.

## License

MIT
