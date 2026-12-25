# Wiring

All grounds must be common. Pin numbers match the constants at the top of each sketch.

## Helmet unit (ESP32 dev board)

| Part | Part pin | ESP32 pin | Notes |
|---|---|---|---|
| IR head sensor (104) | OUT | GPIO34 | HIGH when a head is close. VCC 3.3 V |
| Strap switch (106) | one side | GPIO32 | Other side to GND. Uses internal pull-up, LOW = fastened |
| MPU6050 (108) | SDA, SCL | GPIO21, GPIO22 | VCC 3.3 V, AD0 to GND (address 0x68) |
| NEO-6M GPS (114) | TX, RX | GPIO16 (RX2), GPIO17 (TX2) | 9600 baud |
| SIM800L GSM (116) | TX, RX | GPIO26 (RX1), GPIO27 (TX1) | Needs its own 3.7 to 4.2 V supply that can give 2 A. Do not power it from the ESP32. Add a 1000 uF capacitor |
| Buzzer (112) | via NPN transistor | GPIO25 | Base resistor 1 kOhm |
| Vibration motor (112) | via NPN transistor + diode | GPIO33 | Diode across the motor |
| Response button | one side | GPIO14 | Other side to GND, internal pull-up |
| Battery (120) | Li-ion + regulator | VIN/3V3 | 3.3 V regulator for logic |

## Bike unit (ESP32 dev board)

| Part | ESP32 pin | Notes |
|---|---|---|
| Relay module (204) | GPIO23 | Active-low module assumed. Ignition wire goes through the NO and COM contacts |
| Buzzer | GPIO25 | Via transistor |
| Engine-running sense | GPIO34 | HIGH when engine is on. Use an optocoupler or voltage divider. Never connect 12 V directly |
| Power | 12 V to 5 V converter | From the bike battery |

The relay is wired in series with the ignition line, normally open, so the bike cannot start unless the relay closes.
