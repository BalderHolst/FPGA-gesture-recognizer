#!/usr/bin/env python3

import argparse
import csv
import sys
from datetime import datetime
from pathlib import Path

import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation
from matplotlib.widgets import Button
import serial

from data_collector import SerialDataCollector

NUM_CHANNELS = 6
WINDOW_SECONDS = 10.0
CLASS_NAMES = ("circle", "square", "triangle", "stroke", "idle")
CLASS_KEYS = {str(index + 1): name for index, name in enumerate(CLASS_NAMES)}
RECORDINGS_DIR = Path(__file__).resolve().parent / "recordings"
RECORDING_FACE_COLOR = "#fff0f0"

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
    parser.add_argument(
        "--field-window",
        action="store_true",
        help="Show live accelerometer and gyroscope fields in a Raylib window",
    )
    args = parser.parse_args()

    ser = serial.Serial(
        port=args.port,
        baudrate=args.baudrate,
        timeout=0,
    )

    data_collector = SerialDataCollector(ser, NUM_CHANNELS, WINDOW_SECONDS)
    field_renderer = None
    if args.field_window:
        project_dir = Path(__file__).resolve().parents[1] / "IMU_to_image"
        sys.path.insert(0, str(project_dir / "python"))
        from imu_to_image import ImuToImage

        field_renderer = ImuToImage(project_dir=project_dir)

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
    normal_face_color = ax.get_facecolor()
    start_marker = ax.axvline(
        0,
        color="tab:green",
        linestyle="--",
        linewidth=1.5,
        visible=False,
        label="_nolegend_",
    )
    end_marker = ax.axvline(
        0,
        color="tab:red",
        linestyle=":",
        linewidth=1.5,
        visible=False,
        label="_nolegend_",
    )

    # Place legend to the right of the plot area
    ax.legend(
        loc="upper left",
        bbox_to_anchor=(1.02, 1),
        borderaxespad=0,
        ncol=2,
        fontsize="small",
    )
    fig.subplots_adjust(right=0.66)

    recording_status = fig.text(
        0.70,
        0.18,
        "Not recording",
        ha="left",
        va="center",
        wrap=True,
        fontsize="small",
    )
    recording_counts = fig.text(
        0.70,
        0.02,
        "",
        ha="left",
        va="bottom",
        fontsize="x-small",
    )
    active_recording = None
    recording_start_time = None
    recording_end_time = None

    def update_status(message):
        recording_status.set_text(message)
        fig.canvas.draw_idle()

    def update_recording_counts():
        counts = []
        for class_name in CLASS_NAMES:
            class_dir = RECORDINGS_DIR / class_name
            count = sum(
                path.is_file() for path in class_dir.glob("*.csv")
            )
            counts.append(f"{class_name}: {count}")
        recording_counts.set_text("Recordings:\n" + "\n".join(counts))
        fig.canvas.draw_idle()

    update_recording_counts()

    def start_recording(class_name):
        nonlocal active_recording, recording_start_time, recording_end_time
        if active_recording is not None:
            if active_recording["class_name"] == class_name:
                end_recording()
                return
            end_recording()

        output_dir = RECORDINGS_DIR / class_name
        filename = datetime.now().strftime("%Y%m%d_%H%M%S_%f.csv")
        output_path = output_dir / filename
        try:
            output_dir.mkdir(parents=True, exist_ok=True)
            output_file = output_path.open("x", newline="", encoding="utf-8")
        except OSError as error:
            update_status(f"Could not start recording: {error}")
            return

        writer = csv.writer(output_file)
        try:
            writer.writerow(["timestamp_seconds", *CHANNEL_NAMES])
            output_file.flush()
        except OSError as error:
            output_file.close()
            update_recording_counts()
            update_status(f"Could not write recording: {error}")
            return

        active_recording = {
            "class_name": class_name,
            "file": output_file,
            "path": output_path,
            "writer": writer,
            "sample_count": 0,
        }
        recording_start_time = data_collector.elapsed_seconds()
        recording_end_time = None
        start_marker.set_visible(True)
        end_marker.set_visible(False)
        ax.set_facecolor(RECORDING_FACE_COLOR)
        update_recording_counts()
        update_status(f"Recording {class_name}")

    def end_recording(_event=None):
        nonlocal active_recording, recording_end_time
        if active_recording is None:
            update_status("Not recording")
            return

        recording = active_recording
        recording["file"].close()
        active_recording = None
        recording_end_time = data_collector.elapsed_seconds()
        end_marker.set_visible(True)
        ax.set_facecolor(normal_face_color)
        update_recording_counts()
        update_status(
            f"Saved {recording['sample_count']} samples to "
            f"{recording['path'].relative_to(RECORDINGS_DIR.parent)}"
        )

    def discard_recording(_event=None):
        nonlocal active_recording, recording_start_time, recording_end_time
        if active_recording is None:
            update_status("No active recording to discard")
            return

        recording = active_recording
        recording["file"].close()
        active_recording = None
        ax.set_facecolor(normal_face_color)
        try:
            recording["path"].unlink()
        except OSError as error:
            recording_end_time = data_collector.elapsed_seconds()
            end_marker.set_visible(True)
            update_recording_counts()
            update_status(f"Could not discard recording: {error}")
            return

        recording_start_time = None
        recording_end_time = None
        start_marker.set_visible(False)
        end_marker.set_visible(False)
        update_recording_counts()
        update_status("Recording discarded")

    recording_buttons = []
    for index, class_name in enumerate(CLASS_NAMES):
        button_ax = fig.add_axes([0.70, 0.70 - index * 0.065, 0.27, 0.05])
        button = Button(button_ax, f"Start {class_name} [{index + 1}]")
        button.on_clicked(
            lambda _event, label=class_name: start_recording(label)
        )
        recording_buttons.append(button)

    end_button_ax = fig.add_axes([0.70, 0.30, 0.27, 0.05])
    end_button = Button(end_button_ax, "End recording [0]")
    end_button.on_clicked(end_recording)

    discard_button_ax = fig.add_axes([0.70, 0.23, 0.27, 0.05])
    discard_button = Button(discard_button_ax, "Discard recording [D]")
    discard_button.on_clicked(discard_recording)

    def handle_key_press(event):
        key = event.key.lower() if event.key else ""
        if key in CLASS_KEYS:
            start_recording(CLASS_KEYS[key])
        elif key == "0":
            end_recording()
        elif key == "d":
            discard_recording()

    fig.canvas.mpl_connect("key_press_event", handle_key_press)

    def update(_frame):
        nonlocal field_renderer
        now = data_collector.read_available()

        if recording_start_time is not None:
            marker_x = recording_start_time - now
            start_marker.set_xdata([marker_x, marker_x])
        if recording_end_time is not None:
            marker_x = recording_end_time - now
            end_marker.set_xdata([marker_x, marker_x])

        if active_recording is not None:
            for timestamp, values in data_collector.new_samples:
                active_recording["writer"].writerow([timestamp, *values])
                active_recording["sample_count"] += 1
            if data_collector.new_samples:
                active_recording["file"].flush()

        if field_renderer is not None:
            try:
                field_renderer.add_samples(
                    (
                        (values[0], values[1], values[3], values[4])
                        for _, values in data_collector.new_samples
                    )
                )
            except RuntimeError as error:
                print(f"Live field view stopped: {error}", file=sys.stderr)
                field_renderer.close()
                field_renderer = None

        # Update line artists
        if data_collector.timestamps:
            x = [timestamp - now for timestamp in data_collector.timestamps]
            for ch_idx in range(NUM_CHANNELS):
                lines[ch_idx].set_data(x, list(data_collector.values[ch_idx]))

        return [*lines, start_marker, end_marker]

    def close_resources(_event):
        try:
            if active_recording is not None:
                end_recording()
        finally:
            try:
                if field_renderer is not None:
                    field_renderer.close()
            finally:
                if ser.is_open:
                    ser.close()

    fig.canvas.mpl_connect("close_event", close_resources)

    animation = FuncAnimation(
        fig,
        update,
        interval=1000 / args.fps,
        blit=False,
        cache_frame_data=False,
    )

    try:
        if field_renderer is not None:
            field_renderer.open(live_window=True)
        plt.show()
    finally:
        close_resources(None)


if __name__ == "__main__":
    main()
