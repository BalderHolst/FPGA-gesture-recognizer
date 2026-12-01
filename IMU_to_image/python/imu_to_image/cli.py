import argparse
import subprocess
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
    parser.add_argument("--acc-out", default="accelerometer.png")
    parser.add_argument("--gyro-out", default="gyro.png")
    args = parser.parse_args()

    runner = ImuToImage()

    try:
        if args.csv:
            if not args.csv.is_file():
                parser.error(f"CSV file does not exist or is not a file: {args.csv}")
            acc_path, gyro_path = runner.process_csv(
                args.csv,
                acc_output=args.acc_out,
                gyro_output=args.gyro_out,
                force_compile=args.force_compile,
            )
        else:
            samples = sys.stdin
            acc_path, gyro_path = runner.process_stdin(
                samples,
                acc_output=args.acc_out,
                gyro_output=args.gyro_out,
                force_compile=args.force_compile,
            )
    except FileNotFoundError as error:
        parser.exit(2, f"imu-to-image: error: required file not found: {error.filename}\n")
    except subprocess.CalledProcessError as error:
        parser.exit(2, f"imu-to-image: error: command failed with exit code {error.returncode}\n")

    print(f"Wrote {acc_path} and {gyro_path}")


if __name__ == "__main__":
    main()
