#!/usr/bin/env python3

import argparse

import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation
from matplotlib.colors import to_rgba
import numpy as np
import serial

from data_collector import SerialDataCollector

NUM_CHANNELS = 6
WINDOW_SECONDS = 2.0
CHANNEL_NAMES = [
    "ACC_X", "ACC_Y", "ACC_Z",
    "GYRO_X", "GYRO_Y", "GYRO_Z",
]
PLOT_RANGE = 2 ** 12

def main():
    parser = argparse.ArgumentParser(
        description="Plot accelerometer X/Y samples received over a serial connection."
    )
    parser.add_argument(
        "port",
        help="Serial port, for example /dev/ttyUSB0 or COM3",
    )
    parser.add_argument(
        "-b",
        "--baudrate",
        type=int,
        default=115200,
        help="Serial baud rate (default: 115200)",
    )
    parser.add_argument(
        "--fps",
        type=int,
        default=20,
        help="Plot refresh rate in frames per second (default: 20)",
    )
    args = parser.parse_args()

    ser = serial.Serial(
        port=args.port,
        baudrate=args.baudrate,
        timeout=0,
    )
    data_collector = SerialDataCollector(ser, NUM_CHANNELS, WINDOW_SECONDS)

    fig, ax = plt.subplots(figsize=(6, 6))
    points = ax.scatter([], [], color="tab:blue", edgecolors="none")
    ax.set_title(f"Accelerometer X/Y from {args.port}")
    ax.set_xlabel(CHANNEL_NAMES[0])
    ax.set_ylabel(CHANNEL_NAMES[1])
    ax.set_xlim(-PLOT_RANGE, PLOT_RANGE)
    ax.set_ylim(-PLOT_RANGE, PLOT_RANGE)
    ax.set_aspect("equal", adjustable="box")
    ax.grid(True)
    point_color = to_rgba("tab:blue")

    def update(_frame):
        now = data_collector.read_available()
        timestamps = list(data_collector.timestamps)
        x_values = list(data_collector.values[0])
        y_values = list(data_collector.values[1])

        points.set_offsets(np.column_stack((x_values, y_values)))
        alphas = [
            max(0.0, 1.0 - (now - timestamp) / WINDOW_SECONDS)
            for timestamp in timestamps
        ]
        points.set_facecolors(
            [(*point_color[:3], alpha) for alpha in alphas]
        )
        return (points,)

    def close_serial(_event):
        if ser.is_open:
            ser.close()

    fig.canvas.mpl_connect("close_event", close_serial)
    animation = FuncAnimation(
        fig,
        update,
        interval=1000 / args.fps,
        blit=False,
        cache_frame_data=False,
    )

    try:
        plt.show()
    finally:
        if ser.is_open:
            ser.close()


if __name__ == "__main__":
    main()
