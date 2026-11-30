import argparse
import csv
import random
from pathlib import Path

from .runner import ImuToImage


def random_samples(count: int, seed: int | None = None):
    rng = random.Random(seed)

    for _ in range(count):
        acc_x = rng.uniform(-1.0, 1.0)
        acc_y = rng.uniform(-1.0, 1.0)
        gyro_x = rng.uniform(-1.0, 1.0)
        gyro_y = rng.uniform(-1.0, 1.0)
        yield acc_x, acc_y, gyro_x, gyro_y


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate random dummy IMU samples")
    parser.add_argument("--count", type=int, default=120)
    parser.add_argument("--seed", type=int, default=None)
    parser.add_argument("--save-csv", action="store_true")
    parser.add_argument("--force-compile", action="store_true")
    parser.add_argument("--acc-out", default="random_accelerometer.png")
    parser.add_argument("--gyro-out", default="random_gyro.png")
    args = parser.parse_args()

    samples = list(random_samples(args.count, args.seed))
    runner = ImuToImage()

    if args.save_csv:
        csv_path = runner.project_dir / "generated" / "csv" / "random_imu.csv"
        csv_path.parent.mkdir(parents=True, exist_ok=True)
        with csv_path.open("w", newline="", encoding="utf-8") as csv_file:
            writer = csv.writer(csv_file)
            writer.writerow(("acc_x", "acc_y", "gyro_x", "gyro_y"))
            writer.writerows(samples)
        print(f"Wrote {csv_path}")

    runner.compile_program(force=args.force_compile)
    with runner as imu:
        imu.add_samples(samples)
        acc_path, gyro_path = imu.generate_png(args.acc_out, args.gyro_out)
    print(f"Wrote {acc_path} and {gyro_path}")


if __name__ == "__main__":
    main()
