#!/usr/bin/env python3

import math
import random

from imu_to_image import ImuToImage

SCALE = 60

def main() -> None:
    rng = random.Random(42)
    radius = 15.0
    sample_count = 120

    with ImuToImage() as imu:
        for batch_number, start in enumerate(range(0, sample_count, 30), start=1):
            batch = []

            for i in range(start, start + 30):
                angle = 2.0 * math.pi * i / sample_count

                # The gyroscope is integrated directly into image position.
                # A noisy tangent is used to avoid an unrealistically perfect circle.
                gyro_x = -radius * 2.0 * math.pi / sample_count * math.sin(angle) * SCALE
                gyro_y = radius * 2.0 * math.pi / sample_count * math.cos(angle) * SCALE

                gyro_x += rng.uniform(-1, 1) * 1 * SCALE
                gyro_y += rng.uniform(-1, 1) * 1* SCALE

                batch.append((0.0, 0.0, gyro_x, gyro_y))

            imu.add_samples(batch)
            acc, gyro = imu.generate_png(
                f"circle_acc_{batch_number}.png",
                f"circle_gyro_{batch_number}.png",
            )
            print(f"Generated circle stage {batch_number}: {acc}, {gyro}")


if __name__ == "__main__":
    main()
