import argparse
import csv
import sys
from pathlib import Path

from .runner import ImuToImage


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="imu-to-image",
        description="Compile the C renderer and process IMU samples into PNG images.",
    )
    input_group = parser.add_mutually_exclusive_group(required=True)
    input_group.add_argument("--csv", type=Path, help="read IMU samples from a CSV file")
    input_group.add_argument("--stdin", action="store_true", help="read IMU samples from standard input")
    parser.add_argument("--force-compile", action="store_true")
    parser.add_argument("--out", default="accelerometer.png")
    args = parser.parse_args()

    if args.csv and not args.csv.is_file():
        parser.error(f"CSV file does not exist or is not a file: {args.csv}")

    input_stream = args.csv.open(newline="", encoding="utf-8") if args.csv else sys.stdin
    try:
        reader = csv.DictReader(input_stream)
        if reader.fieldnames is None:
            parser.error("CSV input must include a header")

        columns = {name.strip().upper(): name for name in reader.fieldnames}
        required_columns = ("ACC_X", "ACC_Z", "GYRO_Y")
        missing_columns = set(required_columns) - columns.keys()
        if missing_columns:
            parser.error(f"CSV input is missing columns: {sorted(missing_columns)}")

        runner = ImuToImage()
        runner.compile_program(force=args.force_compile)
        with runner as imu:
            imu.add_samples(
                (
                    float(row[columns["ACC_X"]]),
                    float(row[columns["ACC_Z"]]),
                    float(row[columns["GYRO_Y"]]),
                )
                for row in reader
            )
            image_path = imu.generate_png(args.out)
        print(f"Wrote {image_path}")
    finally:
        if args.csv:
            input_stream.close()


if __name__ == "__main__":
    main()
