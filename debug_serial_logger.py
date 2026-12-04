#!/usr/bin/env python3
"""Forward Arduino Serial lines to the Cursor debug log file."""

import glob
import json
import sys
import time
import urllib.request

LOG_PATH = "/Users/dhananjayarya/Arduino/robot_car/.cursor/debug-986573.log"
INGEST = "http://127.0.0.1:7364/ingest/e3b318ca-761c-4435-bae5-98647a8c6fc7"
SESSION_ID = "986573"
BAUD = 115200


def find_port():
    if len(sys.argv) > 1:
        return sys.argv[1]
    ports = sorted(
        glob.glob("/dev/cu.usbmodem*")
        + glob.glob("/dev/cu.usbserial*")
        + glob.glob("/dev/cu.wchusbserial*")
        + glob.glob("/dev/cu.SLAB_USBtoUART*")
    )
    if not ports:
        raise SystemExit("No Arduino serial port found. Pass the port as an argument.")
    return ports[0]


def emit(payload):
    payload.setdefault("sessionId", SESSION_ID)
    payload.setdefault("runId", "pre-fix")
    payload.setdefault("timestamp", int(time.time() * 1000))
    line = json.dumps(payload)
    with open(LOG_PATH, "a", encoding="utf-8") as f:
        f.write(line + "\n")
    req = urllib.request.Request(
        INGEST,
        data=line.encode("utf-8"),
        headers={
            "Content-Type": "application/json",
            "X-Debug-Session-Id": SESSION_ID,
        },
        method="POST",
    )
    try:
        urllib.request.urlopen(req, timeout=1).read()
    except Exception:
        pass


def main():
    try:
        import serial
    except ImportError:
        raise SystemExit("Install pyserial: python3 -m pip install pyserial")

    print("Writing", LOG_PATH, flush=True)
    emit({
        "hypothesisId": "B",
        "location": "debug_serial_logger.py",
        "message": "logger_start",
        "data": {},
    })
    ser = None

    while True:
        port = find_port()
        try:
            if ser is None or not ser.is_open:
                print("Opening", port, "at", BAUD, flush=True)
                ser = serial.Serial(
                    port=port,
                    baudrate=BAUD,
                    timeout=1,
                    write_timeout=1,
                )
                print("Reading", port, "at", BAUD, flush=True)
                print("Waiting for Serial. Hold FORWARD on the remote.", flush=True)
                time.sleep(2)
            raw = ser.readline()
        except serial.SerialException as exc:
            print("Serial dropped:", exc, flush=True)
            print("Retrying in 2s. Close Serial Monitor if it is open.", flush=True)
            emit({
                "hypothesisId": "B",
                "location": "debug_serial_logger.py",
                "message": "serial_dropped",
                "data": {"error": str(exc)},
            })
            try:
                if ser is not None:
                    ser.close()
            except Exception:
                pass
            ser = None
            time.sleep(2)
            continue

        if not raw:
            continue
        text = raw.decode("utf-8", errors="replace").strip()
        if not text:
            continue
        print(text, flush=True)
        if text.startswith("{") and '"sessionId"' in text:
            try:
                payload = json.loads(text)
                payload.setdefault("runId", "pre-fix")
                emit(payload)
                continue
            except json.JSONDecodeError:
                pass
        emit({
            "hypothesisId": "B",
            "location": "serial",
            "message": "serial_line",
            "data": {"line": text[:240]},
        })


if __name__ == "__main__":
    main()
