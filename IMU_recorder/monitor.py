#!/usr/bin/env python3

import argparse

import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation
import serial

from data_collector import SerialDataCollector

NUM_CHANNELS = 6
WINDOW_SECONDS = 10.0

# Customize channel labels here
CHANNEL_NAMES = [
    "ACC_X", "ACC_Y", "ACC_Z",
    "GYRO_X", "GYRO_Y", "GYRO_Z",
]


def main():
    parser = argparse.ArgumentParser(
        description="Plot 16-channel serial data received as space-separated text lines."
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

    # Set up figure and plot lines
    fig, ax = plt.subplots(figsize=(10, 6))
    lines = []
    for i in range(NUM_CHANNELS):
        (line,) = ax.plot([], [], label=CHANNEL_NAMES[i], linewidth=1, alpha=0.7)
        lines.append(line)

    ax.set_title(f"16-Channel Serial Data from {args.port}")
    ax.set_xlabel("Time ago (seconds)")
    ax.set_ylabel("Value")
    ax.set_ylim(-2 ** 15, 2 ** 15)  # Adjust vertical bounds to suit your dynamic range
    ax.set_xlim(-WINDOW_SECONDS, 0.1)
    ax.grid(True)

    # Place legend to the right of the plot area
    ax.legend(
        loc="upper left",
        bbox_to_anchor=(1.02, 1),
        borderaxespad=0,
        ncol=2,
        fontsize="small",
    )
    fig.tight_layout()

    def update(_frame):
        now = data_collector.read_available()

        # Update line artists
        if data_collector.timestamps:
            x = [timestamp - now for timestamp in data_collector.timestamps]
            for ch_idx in range(NUM_CHANNELS):
                lines[ch_idx].set_data(x, list(data_collector.values[ch_idx]))

        return lines

    def close_serial(_event):
        if ser.is_open:
            ser.close()

    fig.canvas.mpl_connect("close_event", close_serial)

    animation = FuncAnimation(
        fig,
        update,
        interval=1000 / args.fps,
        blit=True,
        cache_frame_data=False,
    )

    try:
        plt.show()
    finally:
        if ser.is_open:
            ser.close()


if __name__ == "__main__":
    main()
