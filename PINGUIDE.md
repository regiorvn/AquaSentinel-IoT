# Flood Detector & Rain Sensor — Hardware Pin Guide

This guide covers the complete wiring for:
1. **Transmitter Node (Field Unit):** YD-RP2040 + JSN-SR04T + LM393 Rain Sensor + CC1101 (433MHz) + Low-Level Trigger Buzzer + 3 Status LEDs + LCD1602 I2C (IIC).
2. **Receiver Node (Base Station):** Arduino Nano + CC1101 (433MHz) connected via USB to the PC / Raspberry Pi running the Flask Web Server.

---

## Critical Voltage Safety Warnings

> **WARNING: RP2040 GPIO pins are strictly 3.3V logic — NOT 5V tolerant!**
>
> 1. **CC1101 VCC MUST connect to `3V3(OUT)` (Pin 36).** Connecting CC1101 to 5V will permanently damage the module.
> 2. **JSN-SR04T `TX` (ECHO) pin** outputs up to 5V when powered from `VBUS` (5V). **Use a voltage divider (1kΩ + 2kΩ resistors)** before connecting `TX` to `GP5` to step 5V down to ~3.33V.
> 3. **Rain Sensor (LM393) VCC** should be powered from **`3V3(OUT)`** so `A0` and `D0` stay within 0–3.3V.
> 4. **Low-Level Trigger Buzzer VCC** should be powered from **`3V3(OUT)`** to prevent 5V back-feeding into `GP12` when the buzzer is OFF (`HIGH`).
> 5. **LCD1602 I2C (IIC) VCC** needs **5V (`VBUS`)** for proper screen contrast and backlight. Because PCF8574 I2C backpacks have pull-up resistors to VCC, using a **3.3V↔5V I2C logic level shifter** on `SDA`/`SCL` is recommended to protect `GP0`/`GP1`.

---

## 1. Transmitter Node Wiring (YD-RP2040)

### Master Pinout Table

| Module | Module Pin | YD-RP2040 GPIO | Physical Pin | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **CC1101 (433MHz)** | 1 — `GND` | `GND` | Pin 23 (or 38) | Common ground |
| **CC1101 (433MHz)** | 2 — `VCC` | `3V3(OUT)` | Pin 36 | **STRICTLY 3.3V** |
| **CC1101 (433MHz)** | 3 — `GDO0` | `GP20` | Pin 26 | Packet TX/RX sync |
| **CC1101 (433MHz)** | 4 — `CSN` | `GP17` | Pin 22 | SPI0 Chip Select |
| **CC1101 (433MHz)** | 5 — `SCK` | `GP18` | Pin 24 | SPI0 Clock |
| **CC1101 (433MHz)** | 6 — `MOSI` | `GP19` | Pin 25 | SPI0 MOSI (TX) |
| **CC1101 (433MHz)** | 7 — `MISO/GDO1` | `GP16` | Pin 21 | SPI0 MISO (RX) |
| **CC1101 (433MHz)** | 8 — `GDO2` | *(Not used)* | — | Optional / leave unconnected |
| **JSN-SR04T** | `GND` | `GND` | Pin 8 | Common ground |
| **JSN-SR04T** | `5V` | `VBUS` | Pin 40 | 5V from USB power |
| **JSN-SR04T** | `RX` (TRIG) | `GP4` | Pin 6 | Trigger input / UART1 TX |
| **JSN-SR04T** | `TX` (ECHO) | `GP5` | Pin 7 | **Via 1kΩ / 2kΩ divider** (see below) |
| **Rain Sensor (LM393)** | `VCC` | `3V3(OUT)` | Pin 36 | 3.3V safe digital supply |
| **Rain Sensor (LM393)** | `GND` | `GND` | Pin 28 | Common ground |
| **Rain Sensor (LM393)** | `D0` | `GP22` | Pin 29 | Digital out (Active LOW = Rain/Wet) |
| **Rain Sensor (LM393)** | `A0` | *(Not used)* | — | Leave unconnected (digital mode) |
| **Buzzer (Low-Trigger)** | `VCC` | `3V3(OUT)` | Pin 36 | Safe 3.3V supply |
| **Buzzer (Low-Trigger)** | `GND` | `GND` | Pin 18 | Common ground |
| **Buzzer (Low-Trigger)** | `I/O` | `GP12` | Pin 16 | LOW = ON, HIGH = OFF |
| **LED 1 (Green - Safe)** | Anode (`+`) | `GP13` | Pin 17 | Through **220Ω–330Ω** resistor |
| **LED 2 (Yellow - Warn)** | Anode (`+`) | `GP14` | Pin 19 | Through **220Ω–330Ω** resistor |
| **LED 3 (Red - Danger)** | Anode (`+`) | `GP15` | Pin 20 | Through **220Ω–330Ω** resistor |
| **LED 1, 2, 3** | Cathodes (`-`) | `GND` | Pin 18 | Common ground |
| **LCD1602 I2C (IIC)** | `GND` | `GND` | Pin 3 | Common ground |
| **LCD1602 I2C (IIC)** | `VCC` | `VBUS` | Pin 40 | 5V for contrast & backlight |
| **LCD1602 I2C (IIC)** | `SDA` | `GP0` (`I2C0 SDA`) | Pin 1 | Data line (auto-detects `0x27`/`0x3F`) |
| **LCD1602 I2C (IIC)** | `SCL` | `GP1` (`I2C0 SCL`) | Pin 2 | Clock line |

---

### JSN-SR04T Voltage Divider Diagram (5V → 3.3V)

```text
JSN-SR04T TX (ECHO, 5V) ──[ 1kΩ ]──┬──> YD-RP2040 GP5 (Pin 7) [~3.33V]
                                   │
                                [ 2kΩ ]
                                   │
                                  GND
```
*(You can also use 10kΩ + 20kΩ instead of 1kΩ + 2kΩ.)*

> **JSN-SR04T Mode Note:**
> - **Default (No resistor on R27/R19):** Works as Trigger/Echo (`RX` = TRIG, `TX` = ECHO). Set `JSN_MODE = "TRIG_ECHO"` in `pico_transmitter/config.py`.
> - **UART Mode (Resistor soldered on R27/R19):** Works as 9600-baud UART. Because `GP4` (`UART1 TX`) and `GP5` (`UART1 RX`) are used, **no rewiring is needed** — just change `JSN_MODE = "UART"` in `config.py`.

---

### LED Wiring Diagram

```text
GP13 (Pin 17) ──[ 220Ω ]──|>|── GND   (LED 1: Green  - SAFE)
GP14 (Pin 19) ──[ 220Ω ]──|>|── GND   (LED 2: Yellow - WARNING / RAIN)
GP15 (Pin 20) ──[ 220Ω ]──|>|── GND   (LED 3: Red    - DANGER / FLOOD)
```

---

### YD-RP2040 Transmitter Pin Map (Visual)

```text
                      ┌────[ USB-C ]────┐
LCD1602 SDA ─ GP0   1 │ ●             ● │ 40  VBUS (5V) ──> JSN-SR04T & LCD1602 VCC
LCD1602 SCL ─ GP1   2 │ ●             ● │ 39  VSYS
LCD1602 GND ─ GND   3 │ ●             ● │ 38  GND
              GP2   4 │ ●             ● │ 37  3V3_EN
              GP3   5 │ ●             ● │ 36  3V3(OUT) ───> CC1101, Rain, Buzzer VCC
JSN RX(TRIG)─ GP4   6 │ ●             ● │ 35  ADC_VREF
JSN TX(ECHO)*─GP5   7 │ ●             ● │ 34  GP28
JSN GND ───── GND   8 │ ●             ● │ 33  GND
              GP6   9 │ ●             ● │ 32  GP27
              GP7  10 │ ●             ● │ 31  GP26
              GP8  11 │ ●             ● │ 30  RUN
              GP9  12 │ ●             ● │ 29  GP22 ──────── Rain D0
              GND  13 │ ●             ● │ 28  GND ───────── Rain GND
             GP10  14 │ ●             ● │ 27  GP21
             GP11  15 │ ●             ● │ 26  GP20 ──────── CC1101 GDO0 (Pin 3)
Buzzer I/O ──GP12  16 │ ●             ● │ 25  GP19 (MOSI) ─ CC1101 MOSI (Pin 6)
LED 1 (Grn) ─GP13  17 │ ●             ● │ 24  GP18 (SCK) ── CC1101 SCK  (Pin 5)
Buz/LED GND ─ GND  18 │ ●             ● │ 23  GND ───────── CC1101 GND  (Pin 1)
LED 2 (Yel) ─GP14  19 │ ●             ● │ 22  GP17 (CSN) ── CC1101 CSN  (Pin 4)
LED 3 (Red) ─GP15  20 │ ●             ● │ 21  GP16 (MISO) ─ CC1101 MISO (Pin 7)
                      └─────────────────┘
* GP5 connects to JSN-SR04T TX through the 1kΩ / 2kΩ voltage divider.
```

---

## 2. Receiver Node Wiring (Other Side — Arduino Nano USB Bridge to Flask Server)

The receiver side uses an **Arduino Nano** wired to the second **CC1101 433MHz module**, plugged into your PC, laptop, or Raspberry Pi via USB. Upload `arduino_receiver/arduino_receiver.ino` (uses built-in `SPI.h`, zero external libraries).

> **CRITICAL 5V→3.3V WARNING (Arduino Nano + CC1101):**
> - **CC1101 `VCC` MUST connect to Arduino Nano `3V3` (NEVER `5V`)!**
> - Arduino Nano SPI outputs (`CSN=D10`, `MOSI=D11`, `SCK=D13`) are **5V logic**, while CC1101 is **3.3V logic**. Use a **3.3V logic level shifter** or a **1kΩ + 2kΩ resistor voltage divider** on `D10`, `D11`, and `D13` to protect the CC1101. (`MISO=D12` and `GDO0=D2` connect directly.)

| CC1101 Pin | Signal | Arduino Nano Pin | Notes |
| :--- | :--- | :--- | :--- |
| 1 | `GND` | `GND` | Common ground |
| 2 | `VCC` | `3V3` | **STRICTLY 3.3V — never 5V!** |
| 3 | `GDO0` | `D2` | Direct (3.3V output from CC1101) |
| 4 | `CSN` | `D10` | Via level shifter / 1kΩ+2kΩ divider |
| 5 | `SCK` | `D13` | Via level shifter / 1kΩ+2kΩ divider |
| 6 | `MOSI` | `D11` | Via level shifter / 1kΩ+2kΩ divider |
| 7 | `MISO/GDO1` | `D12` | Direct (3.3V output from CC1101) |
| 8 | `GDO2` | `D3` | Optional (direct) |

*(Voltage divider for each of `D10`, `D11`, `D13`: `Nano Pin ──[1kΩ]──┬──> CC1101 Pin` and `┬──[2kΩ]── GND`.)*

---

## 3. Calibration & Mounting Notes

1. **JSN-SR04T Dead Zone:** The JSN-SR04T waterproof probe cannot measure objects closer than **~20–25 cm**. Mount the sensor at least **30 cm above** the maximum possible flood level.
2. **Set `SENSOR_MOUNT_HEIGHT_CM`:** In `pico_transmitter/config.py`, measure the distance from the ultrasonic sensor face down to the dry ground / riverbed (e.g., `200.0` cm). Water level is computed as:
   $$\text{Water Level (cm)} = \text{Mount Height (cm)} - \text{Measured Distance (cm)}$$
3. **Rain Sensor Potentiometer:** Turn the blue trimpot on the LM393 board while sprinkling water on the rain pad until the onboard `DO-LED` turns ON at your desired sensitivity.
4. **433MHz Antenna:** Always solder or attach a 433MHz helical or ~17.3 cm straight wire antenna to the `ANT` pad on **both** CC1101 modules for maximum range.
