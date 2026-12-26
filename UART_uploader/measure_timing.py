#!/usr/bin/env python3
"""Run the timing commands on the board and save the results.

For each network, the board classifies live IMU windows and reports how long each step
takes. It then swaps between the CNN and the SNN and reports the reconfiguration time.
All times are measured on the board, in microseconds.

Example:
  python UART_uploader/measure_timing.py --port /dev/ttyUSB1
"""

import argparse
import csv
import time
from pathlib import Path

import serial

HERE = Path(__file__).resolve().parent
NETWORKS = [f"{model} {name}" for model in ("CNN", "SNN") for name in ("RAW", "FIR", "IIR")]
FIELDS = ["command", "network", "step", "n", "mean_us", "std_us", "min_us", "max_us"]


def command(port, line: str, end: str, timeout: float) -> list[str]:
    """Send a command and return the response lines up to the one starting with end."""
    port.write(f"{line}\r".encode("ascii"))
    lines = []
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        text = port.readline().decode("ascii", errors="replace").strip()
        if not text:
            continue
        lines.append(text)
        if text.startswith("ERROR"):
            raise RuntimeError(f"{line}: {text}")
        if text.startswith(end):
            return lines
    raise TimeoutError(f"{line}: no {end!r} within {timeout} s")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", required=True)
    parser.add_argument("--predictions", type=int, default=100, help="per network")
    parser.add_argument("--swaps", type=int, default=20, help="per filter")
    parser.add_argument("--results", type=Path, default=HERE / "timing_results.csv")
    parser.add_argument("--log", type=Path, default=HERE / "timing_log.txt")
    args = parser.parse_args()

    rows = []
    log = []

    def measure(name: str, line: str, end: str, timeout: float) -> None:
        lines = command(port, line, end, timeout)
        log.extend([f"> {line}  ({name})", *lines, ""])
        for text in lines:
            fields = text.split()
            if fields[0] == "TIMING" and len(fields) == 7 and fields[2].isdigit():
                rows.append(dict(zip(FIELDS, [line, name, *fields[1:]])))
            if fields[0] in ("TIMING", "SAMPLES", "SAMPLE"):
                print(text)

    with serial.Serial(args.port, 115200, timeout=0.25) as port:
        port.write(b"\r")
        time.sleep(0.3)
        port.reset_input_buffer()
        for name in NETWORKS:
            print(f"\n=== {name} ===")
            command(port, name, f"OK {name}", 10)
            measure(name, f"TIMING {args.predictions}", "OK TIMING", 20 + args.predictions / 5)
        for name in NETWORKS[:3]:
            print(f"\n=== DFX, {name} and SNN {name.split()[1]} ===")
            command(port, name, f"OK {name}", 10)
            measure(name, f"TIMING DFX {args.swaps}", "OK TIMING DFX", 20 + args.swaps)
            if name == "CNN RAW":
                print("\n=== Sampling ===")
                command(port, "IMU RAW", "OK IMU RAW", 10)
                command(port, "IMU STOP", "OK IMU STOP", 10)
                measure("IMU RAW", "SAMPLE TEST", "OK SAMPLE TEST", 20)

    with args.results.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        writer.writerows(rows)
    args.log.write_text("\n".join(log), encoding="utf-8")
    print(f"\nSaved {args.results} and {args.log}")


if __name__ == "__main__":
    main()
