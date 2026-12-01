#!/usr/bin/env python3

import math
import random

from imu_to_image import ImuToImage

SAMPLE_DT = 0.01
GYRO_COUNTS_PER_DPS = 131.0

def main() -> None:
    rng = random.Random(42)
    radius = 15.0
    sample_count = 240
    circle_rate = 2.0 * math.pi / (sample_count * SAMPLE_DT)
    frame_rotation_rate = 0.5
    gyro_y = frame_rotation_rate * 180.0 / math.pi * GYRO_COUNTS_PER_DPS

    with ImuToImage() as imu:
        for batch_number, start in enumerate(range(0, sample_count, 30), start=1):
            batch = []

            for i in range(start, start + 30):
                angle = (i + 1) * SAMPLE_DT * circle_rate
                frame_angle = (i + 1) * SAMPLE_DT * frame_rotation_rate
                world_acc_x = -radius * circle_rate**2 * math.cos(angle)
                world_acc_z = -radius * circle_rate**2 * math.sin(angle)
                cos_frame = math.cos(frame_angle)
                sin_frame = math.sin(frame_angle)
                acc_x = cos_frame * world_acc_x - sin_frame * world_acc_z
                acc_z = sin_frame * world_acc_x + cos_frame * world_acc_z

                acc_x += rng.uniform(-1.0, 1.0)
                acc_z += rng.uniform(-1.0, 1.0)
                batch.append((acc_x, acc_z, gyro_y))

            imu.add_samples(batch)
            image = imu.generate_png(f"circle_{batch_number}.png")
            print(f"Generated circle stage {batch_number}: {image}")


if __name__ == "__main__":
    main()
