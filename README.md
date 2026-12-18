# Flood Detector & Rain Sensor (YD-RP2040 + CC1101 + Flask)

Complete wireless flood-monitoring system with rain sensor integration:

- **Field Unit (`pico_transmitter/`):** YD-RP2040 + JSN-SR04T waterproof ultrasonic sensor + LM393 rain sensor + Low-Level Trigger Buzzer + 3 Status LEDs + LCD1602 I2C + CC1101 433MHz transceiver.
- **Receiver Bridge (`arduino_receiver/`):** Arduino Nano + CC1101 433MHz transceiver forwarding packets over USB Serial as JSON (115200 baud).
- **Web Dashboard (`flask_server/`):** Python Flask server with real-time dashboard, JSON file logging (`flood_data.json`), CSV export, audio alarm toggle, and built-in `--demo` simulator.

See [`PINGUIDE.md`](PINGUIDE.md) for the complete wiring tables, voltage divider diagram, and safety warnings.

---

## Quick Start

### 1. Flash MicroPython to Both YD-RP2040 Boards
1. Hold the **BOOT** button on the YD-RP2040 while plugging in USB-C.
2. Copy the latest Raspberry Pi Pico MicroPython `.uf2` firmware onto the `RPI-RP2` drive.
3. Open **Thonny IDE** and select **MicroPython (Raspberry Pi Pico)**.

### 2. Upload Field Transmitter Firmware
Upload all files inside `pico_transmitter/` to the **Transmitter YD-RP2040**:
- `config.py` (adjust `SENSOR_MOUNT_HEIGHT_CM`, `WATER_WARN_CM`, `WATER_DANGER_CM`, and `JSN_MODE`)
- `cc1101.py`
- `lcd_i2c.py`
- `main.py`

### 3. Upload Receiver Firmware (Arduino Nano)
1. Open `arduino_receiver/arduino_receiver.ino` in **Arduino IDE**.
2. Select **Tools → Board → Arduino Nano** (and **Processor → ATmega328P** or **ATmega328P (Old Bootloader)** if upload fails).
3. Select the Nano's COM port and click **Upload**. *(No external libraries needed.)*

### 4. Run the Flask Web Server
```powershell
cd flask_server
pip install -r requirements.txt

# Option A: Auto-detect Receiver Pico USB port
python app.py --port auto

# Option B: Specify COM port explicitly (Windows) or /dev/ttyACM0 (Linux/RPi)
python app.py --port COM5

# Option C: Test the dashboard right away without hardware attached
python app.py --demo
```

Open **http://127.0.0.1:5000** in your browser.
