import argparse
import csv
import sys
from datetime import datetime
from pathlib import Path

import serial


def parse_stat_line(line: str) -> dict | None:
    fields = {}
    for part in line.split(","):
        if "=" in part:
            k, v = part.split("=", 1)
            fields[k.strip()] = v.strip()
    return fields


def main() -> None:
    parser = argparse.ArgumentParser(description="ESP32 - Serial Monitor")
    parser.add_argument(
        "--port", default="/dev/ttyACM0", help="Serial port (default: /dev/ttyACM0)"
    )
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--out", default="console_log.csv", help="Output CSV file path")
    args = parser.parse_args()

    out_path = Path(args.out)
    print(f"[INFO] Connecting to {args.port} @ {args.baud} baud...")
    print(f"[INFO] Logging to {out_path.resolve()} (Press Ctrl+C to stop)")

    try:
        ser = serial.Serial(args.port, args.baud, timeout=1.0)
        ser.dtr = False
        ser.rts = False
    except serial.SerialException as e:
        print(f"[ERROR] Could not open {args.port}: {e}", file=sys.stderr)
        sys.exit(1)

    with ser, out_path.open("w", newline="", encoding="utf-8") as csv_file:
        writer = csv.writer(csv_file)
        writer.writerow(["host_timestamp", "uptime_ms", "usb_rx", "raw_line"])

        try:
            while True:
                raw_bytes = ser.readline()
                if not raw_bytes:
                    continue

                line = raw_bytes.decode("utf-8", errors="replace").strip()
                if not line:
                    continue

                ts = datetime.now().isoformat(timespec="milliseconds")
                print(f"[{ts}] {line}")

                stats = parse_stat_line(line)
                if stats:
                    writer.writerow(
                        [
                            ts,
                            stats.get("uptime_ms", ""),
                            stats.get("usb_rx", ""),
                            line,
                        ]
                    )
                else:
                    writer.writerow([ts, "", "", "", line])

                csv_file.flush()

        except KeyboardInterrupt:
            print("\n[INFO] Stopping...")


if __name__ == "__main__":
    main()
