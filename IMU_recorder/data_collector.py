from collections import deque
import time


class SerialDataCollector:
    def __init__(self, serial_port, num_channels, window_seconds):
        self.serial_port = serial_port
        self.num_channels = num_channels
        self.window_seconds = window_seconds
        self.timestamps = deque()
        self.values = [deque() for _ in range(num_channels)]

        self._start_time = time.monotonic()
        self._line_buffer = ""

    def read_available(self):
        raw_bytes = self.serial_port.read(self.serial_port.in_waiting or 1)
        if raw_bytes:
            self._line_buffer += raw_bytes.decode("utf-8", errors="ignore")

            while "\n" in self._line_buffer:
                line_str, self._line_buffer = self._line_buffer.split("\n", 1)
                line_str = line_str.strip()
                print(line_str)
                if not line_str:
                    continue

                parts = line_str.split()
                if len(parts) != self.num_channels:
                    continue

                try:
                    parsed_values = [float(part) for part in parts]
                except ValueError:
                    continue

                timestamp = time.monotonic() - self._start_time
                self.timestamps.append(timestamp)
                for channel_index, value in enumerate(parsed_values):
                    self.values[channel_index].append(value)

        now = time.monotonic() - self._start_time
        cutoff = now - self.window_seconds
        while self.timestamps and self.timestamps[0] < cutoff:
            self.timestamps.popleft()
            for channel_values in self.values:
                channel_values.popleft()

        return now
