import argparse
import csv
import random
from pathlib import Path

from .runner import ImuToImage


def random_samples(count: int, seed: int | None = None):
    rng = random.Random(seed)

    for _ in range(count):
        acc_x = rng.uniform(-1.0, 1.0)
        acc_z = rng.uniform(-1.0, 1.0)
        gyro_y = rng.uniform(-1.0, 1.0)
        yield acc_x, acc_z, gyro_y


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate random dummy IMU samples")
    parser.add_argument("--count", type=int, default=120)
    parser.add_argument("--seed", type=int, default=None)
    parser.add_argument("--save-csv", action="store_true")
    parser.add_argument("--force-compile", action="store_true")
    parser.add_argument("--out", default="random_accelerometer.png")
    args = parser.parse_args()

    samples = list(random_samples(args.count, args.seed))
    runner = ImuToImage()

    if args.save_csv:
        csv_path = runner.project_dir / "generated" / "csv" / "random_imu.csv"
        csv_path.parent.mkdir(parents=True, exist_ok=True)
        with csv_path.open("w", newline="", encoding="utf-8") as csv_file:
            writer = csv.writer(csv_file)
            writer.writerow(("acc_x", "acc_z", "gyro_y"))
            writer.writerows(samples)
        print(f"Wrote {csv_path}")

    runner.compile_program(force=args.force_compile)
    with runner as imu:
        imu.add_samples(samples)
        image_path = imu.generate_png(args.out)
    print(f"Wrote {image_path}")


if __name__ == "__main__":
    main()
