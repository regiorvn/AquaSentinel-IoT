"""
Flood Monitor & Rain Sensor — Flask Web Server (Base Station)

Reads JSON telemetry lines over USB Serial from the Receiver (Arduino Nano / YD-RP2040 + CC1101),
stores readings in a local JSON file (flood_data.json), and serves a real-time web monitoring dashboard.

Usage:
  python app.py --port COM5          # Connect to Receiver on COM5
  python app.py --port auto          # Auto-detect USB serial port
  python app.py --demo               # Run with simulated live sensor data
"""

import argparse
import csv
import io
import json
import math
import os
import random
import sys
import threading
import time
from datetime import datetime, timezone

from flask import Flask, Response, jsonify, render_template, request

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    serial = None


if getattr(sys, "frozen", False):
    RESOURCE_DIR = sys._MEIPASS
    BASE_DIR = os.path.dirname(sys.executable)
else:
    RESOURCE_DIR = os.path.dirname(os.path.abspath(__file__))
    BASE_DIR = RESOURCE_DIR

DATA_PATH = os.path.join(BASE_DIR, "flood_data.json")
MAX_STORED_READINGS = 1000

app = Flask(
    __name__,
    template_folder=os.path.join(RESOURCE_DIR, "templates"),
    static_folder=os.path.join(RESOURCE_DIR, "static"),
)

# Shared runtime state protected by a lock
state_lock = threading.Lock()
readings_store = []
latest_reading = None
serial_status = {
    "mode": "serial",
    "port": None,
    "connected": False,
    "last_error": None,
}

# Thresholds (mirror pico_transmitter/config.py for UI visualization)
CONFIG_META = {
    "mount_height_cm": 200.0,
    "water_warn_cm": 40.0,
    "water_danger_cm": 90.0,
}


# ---------------------------------------------------------------------------
# JSON File Storage
# ---------------------------------------------------------------------------
def _write_json_file(data):
    tmp_path = DATA_PATH + ".tmp"
    with open(tmp_path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
    os.replace(tmp_path, DATA_PATH)


def init_storage():
    global readings_store, latest_reading
    with state_lock:
        if os.path.exists(DATA_PATH):
            try:
                with open(DATA_PATH, "r", encoding="utf-8") as f:
                    loaded = json.load(f)
                if isinstance(loaded, list):
                    readings_store = loaded[-MAX_STORED_READINGS:]
                else:
                    readings_store = []
            except (OSError, json.JSONDecodeError):
                readings_store = []
        else:
            readings_store = []
            _write_json_file(readings_store)

        latest_reading = readings_store[-1] if readings_store else None


def save_reading(record):
    global latest_reading
    ts = datetime.now(timezone.utc).astimezone().isoformat(timespec="seconds")
    row = {
        "timestamp": ts,
        "node": str(record.get("node", "FD1")),
        "seq": record.get("seq"),
        "distance_cm": record.get("distance_cm"),
        "water_level_cm": record.get("water_level_cm"),
        "is_raining": bool(record.get("is_raining", False)),
        "status": str(record.get("status", "SAFE")).upper(),
        "rssi_dbm": record.get("rssi_dbm"),
    }

    with state_lock:
        readings_store.append(row)
        if len(readings_store) > MAX_STORED_READINGS:
            del readings_store[:-MAX_STORED_READINGS]
        _write_json_file(readings_store)
        latest_reading = row


def fetch_history(limit=100):
    limit = max(1, min(limit, MAX_STORED_READINGS))
    with state_lock:
        return [dict(item) for item in readings_store[-limit:]]


# ---------------------------------------------------------------------------
# Serial Reader Background Thread
# ---------------------------------------------------------------------------
def detect_receiver_port():
    if serial is None:
        return None
    ports = list(serial.tools.list_ports.comports())
    # Prefer Arduino Nano (CH340=1A86, FTDI=0403, Arduino=2341) first, then Pico (2E8A)
    for p in ports:
        desc = (p.description or "").lower()
        hwid = (p.hwid or "").lower()
        if any(k in hwid or k in desc for k in ("1a86", "0403", "2341", "ch340", "ftdi", "arduino")):
            return p.device
    for p in ports:
        desc = (p.description or "").lower()
        hwid = (p.hwid or "").lower()
        if "2e8a" in hwid or "pico" in desc or "rp2040" in desc or "usb serial" in desc:
            return p.device
    return ports[0].device if ports else None


def serial_worker(port_arg, baudrate):
    if serial is None:
        with state_lock:
            serial_status["connected"] = False
            serial_status["last_error"] = "pyserial is not installed (pip install pyserial)"
        return

    while True:
        target_port = detect_receiver_port() if port_arg == "auto" else port_arg
        if not target_port:
            with state_lock:
                serial_status["port"] = None
                serial_status["connected"] = False
                serial_status["last_error"] = "No serial port detected. Plug in Receiver (Arduino Nano / Pico)."
            time.sleep(2.0)
            continue

        try:
            with serial.Serial(target_port, baudrate=baudrate, timeout=1.0) as ser:
                with state_lock:
                    serial_status["port"] = target_port
                    serial_status["connected"] = True
                    serial_status["last_error"] = None
                print(f"[SERIAL] Connected to Receiver on {target_port} @ {baudrate}")

                while True:
                    raw_line = ser.readline()
                    if not raw_line:
                        continue
                    line = raw_line.decode("utf-8", errors="ignore").strip()
                    if not line.startswith("{"):
                        continue
                    try:
                        data = json.loads(line)
                    except json.JSONDecodeError:
                        continue

                    # Ignore boot event messages; store telemetry packets
                    if "event" in data:
                        print(f"[RECEIVER] {data}")
                        continue
                    if "status" in data:
                        save_reading(data)
        except Exception as exc:
            with state_lock:
                serial_status["port"] = target_port
                serial_status["connected"] = False
                serial_status["last_error"] = str(exc)
            print(f"[SERIAL] Disconnected ({exc}). Retrying in 2s...")
            time.sleep(2.0)


# ---------------------------------------------------------------------------
# Demo Simulator Background Thread (--demo)
# ---------------------------------------------------------------------------
def demo_worker():
    with state_lock:
        serial_status["mode"] = "demo"
        serial_status["port"] = "SIMULATED"
        serial_status["connected"] = True
        serial_status["last_error"] = None

    seq = 0
    t = 0.0
    while True:
        seq += 1
        t += 0.18
        # Smooth wave rising from ~15 cm up to ~115 cm and back down
        water_cm = round(max(5.0, 60.0 + 55.0 * math.sin(t) + random.uniform(-2.0, 2.0)), 1)
        dist_cm = round(max(20.0, CONFIG_META["mount_height_cm"] - water_cm), 1)
        is_raining = math.sin(t + 0.6) > 0.1

        if water_cm >= CONFIG_META["water_danger_cm"]:
            status = "DANGER"
        elif water_cm >= CONFIG_META["water_warn_cm"] or is_raining:
            status = "WARNING"
        else:
            status = "SAFE"

        save_reading(
            {
                "node": "FD1-DEMO",
                "seq": seq,
                "distance_cm": dist_cm,
                "water_level_cm": water_cm,
                "is_raining": is_raining,
                "status": status,
                "rssi_dbm": round(random.uniform(-68.0, -52.0), 1),
            }
        )
        time.sleep(2.0)


# ---------------------------------------------------------------------------
# Flask Routes
# ---------------------------------------------------------------------------
@app.route("/")
def index():
    return render_template("index.html", config=CONFIG_META)


@app.route("/api/latest")
def api_latest():
    with state_lock:
        reading = dict(latest_reading) if latest_reading else None
        conn = dict(serial_status)

    # Check if latest reading is fresh (within 10 seconds)
    node_online = False
    if reading and reading.get("timestamp"):
        try:
            dt = datetime.fromisoformat(reading["timestamp"])
            age_s = (datetime.now(dt.tzinfo) - dt).total_seconds()
            node_online = age_s <= 10.0
        except Exception:
            node_online = False

    return jsonify(
        {
            "reading": reading,
            "node_online": node_online,
            "receiver": conn,
            "config": CONFIG_META,
        }
    )


@app.route("/api/history")
def api_history():
    limit = request.args.get("limit", default=60, type=int)
    return jsonify({"readings": fetch_history(limit=limit)})


@app.route("/api/ingest", methods=["POST"])
def api_ingest():
    """Optional HTTP endpoint to push telemetry directly (useful for testing or Wi-Fi nodes)."""
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        return jsonify({"error": "Expected JSON object"}), 400
    save_reading(data)
    return jsonify({"ok": True})


@app.route("/api/export.csv")
def api_export_csv():
    rows = fetch_history(limit=1000)
    output = io.StringIO()
    writer = csv.writer(output)
    writer.writerow(
        [
            "timestamp",
            "node",
            "seq",
            "distance_cm",
            "water_level_cm",
            "is_raining",
            "status",
            "rssi_dbm",
        ]
    )
    for r in rows:
        writer.writerow(
            [
                r["timestamp"],
                r["node"],
                r["seq"],
                r["distance_cm"],
                r["water_level_cm"],
                r["is_raining"],
                r["status"],
                r["rssi_dbm"],
            ]
        )
    return Response(
        output.getvalue(),
        mimetype="text/csv",
        headers={"Content-Disposition": "attachment; filename=flood_telemetry.csv"},
    )


def main():
    parser = argparse.ArgumentParser(description="Flood Detector Flask Base Station")
    parser.add_argument("--host", default="0.0.0.0", help="Bind host (default: 0.0.0.0)")
    parser.add_argument("--port", dest="serial_port", default="auto", help="Serial port (e.g. COM5, /dev/ttyACM0, or auto)")
    parser.add_argument("--baud", type=int, default=115200, help="USB serial baudrate (default: 115200)")
    parser.add_argument("--http-port", type=int, default=5000, help="Flask HTTP port (default: 5000)")
    parser.add_argument("--demo", action="store_true", help="Run with simulated live sensor data")
    args = parser.parse_args()

    init_storage()

    if args.demo:
        t = threading.Thread(target=demo_worker, daemon=True)
    else:
        t = threading.Thread(target=serial_worker, args=(args.serial_port, args.baud), daemon=True)
    t.start()

    print(f"[FLASK] Dashboard available at http://127.0.0.1:{args.http_port}")
    app.run(host=args.host, port=args.http_port, debug=False, use_reloader=False)


if __name__ == "__main__":
    main()
