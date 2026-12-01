import subprocess
from pathlib import Path


class ImuToImage:
    """Persistent Python API for the C IMU-to-image executable."""

    SAMPLE_BATCH_SIZE = 64

    def __init__(
        self,
        project_dir: Path | None = None,
        executable_name: str = "imu_demo",
    ) -> None:
        self.project_dir = project_dir or Path(__file__).resolve().parents[2]
        self.c_dir = self.project_dir / "c"
        self.build_dir = self.project_dir / "generated" / "build"
        self.image_dir = self.project_dir / "generated" / "images"
        self.executable = self.build_dir / executable_name
        self.process: subprocess.Popen[str] | None = None

        self.build_dir.mkdir(parents=True, exist_ok=True)
        self.image_dir.mkdir(parents=True, exist_ok=True)

    def compile_program(self, force: bool = False, raylib: bool = False) -> Path:
        source = self.c_dir / "main.c"
        header = self.c_dir / "imu_to_image.h"
        image_writer = self.c_dir / "thirdparty" / "stb_image_write.h"
        if raylib:
            live_build_dir = self.build_dir / "raylib"
            subprocess.run(
                [
                    "cmake",
                    "-S", str(self.c_dir),
                    "-B", str(live_build_dir),
                    "-DCMAKE_BUILD_TYPE=Release",
                ],
                check=True,
            )
            build_command = [
                "cmake", "--build", str(live_build_dir),
                "--target", "imu_demo_live",
            ]
            if force:
                build_command.append("--clean-first")
            subprocess.run(build_command, check=True)
            return live_build_dir / "imu_demo_live"

        executable = self.executable

        rebuild = force or not executable.exists()
        if executable.exists():
            executable_time = executable.stat().st_mtime
            rebuild = rebuild or source.stat().st_mtime > executable_time
            rebuild = rebuild or header.stat().st_mtime > executable_time
            rebuild = rebuild or image_writer.stat().st_mtime > executable_time

        if rebuild:
            subprocess.run(
                [
                    "gcc", "-std=c11", "-Wall", "-Wextra", "-Wpedantic",
                    str(source), "-lm", "-o", str(executable),
                ],
                cwd=self.c_dir,
                check=True,
            )
        return executable

    def open(
        self, force_compile: bool = False, live_window: bool = False
    ) -> "ImuToImage":
        if self.process is not None:
            raise RuntimeError("The IMU connection is already open")

        executable = self.compile_program(force=force_compile, raylib=live_window)
        self.process = subprocess.Popen(
            [str(executable), "--live-server" if live_window else "--server"],
            cwd=self.project_dir,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        return self

    def _command(self, command: str) -> str:
        if self.process is None or self.process.stdin is None or self.process.stdout is None:
            raise RuntimeError("Open the IMU connection before sending commands")

        try:
            self.process.stdin.write(command + "\n")
            self.process.stdin.flush()
        except BrokenPipeError as error:
            raise RuntimeError("The C process stopped unexpectedly") from error

        response = self.process.stdout.readline().strip()
        if not response:
            raise RuntimeError("The C process stopped unexpectedly")
        if " ERROR " in f" {response} ":
            raise RuntimeError(response)
        return response

    def add_sample(
        self,
        acc_x: float,
        acc_y: float,
        gyro_x: float,
        gyro_y: float,
    ) -> None:
        response = self._command(
            f"SAMPLE {acc_x:.9g} {acc_y:.9g} {gyro_x:.9g} {gyro_y:.9g}"
        )
        if response != "SAMPLE OK":
            raise RuntimeError(response)

    def add_samples(self, samples) -> None:
        commands = []
        for sample in samples:
            if len(sample) != 4:
                if commands:
                    self._send_sample_batch(commands)
                raise ValueError("Each sample must contain acc_x, acc_y, gyro_x, and gyro_y")
            try:
                commands.append(
                    f"SAMPLE {sample[0]:.9g} {sample[1]:.9g} "
                    f"{sample[2]:.9g} {sample[3]:.9g}"
                )
            except (TypeError, ValueError, OverflowError):
                if commands:
                    self._send_sample_batch(commands)
                raise
            if len(commands) == self.SAMPLE_BATCH_SIZE:
                self._send_sample_batch(commands)
                commands.clear()

        if commands:
            self._send_sample_batch(commands)

    def _send_sample_batch(self, commands: list[str]) -> None:
        if self.process is None or self.process.stdin is None or self.process.stdout is None:
            raise RuntimeError("Open the IMU connection before sending commands")

        try:
            self.process.stdin.write("".join(command + "\n" for command in commands))
            self.process.stdin.flush()
        except BrokenPipeError as error:
            raise RuntimeError("The C process stopped unexpectedly") from error

        failure: RuntimeError | None = None
        for _ in commands:
            response = self.process.stdout.readline().strip()
            if not response:
                raise RuntimeError("The C process stopped unexpectedly")
            if response != "SAMPLE OK" and failure is None:
                failure = RuntimeError(response)

        if failure is not None:
            raise failure

    def generate_png(
        self,
        acc_output: str = "accelerometer.png",
        gyro_output: str = "gyro.png",
    ) -> tuple[Path, Path]:
        acc_path = self.image_dir / acc_output
        gyro_path = self.image_dir / gyro_output
        response = self._command(f"PNG {acc_path} {gyro_path}")

        if not response.startswith("PNG OK"):
            raise RuntimeError(response)
        return acc_path, gyro_path

    def reset(self) -> None:
        response = self._command("RESET")
        if response != "RESET OK":
            raise RuntimeError(response)

    def close(self) -> None:
        if self.process is None:
            return

        try:
            if self.process.stdin is not None and self.process.poll() is None:
                try:
                    self.process.stdin.write("EXIT\n")
                    self.process.stdin.flush()
                except BrokenPipeError:
                    pass
            if self.process.stdout is not None and self.process.poll() is None:
                self.process.stdout.readline()
        finally:
            self.process.stdin.close() if self.process.stdin is not None else None
            if self.process.poll() is None:
                self.process.terminate()
            self.process.wait(timeout=2)
            self.process = None

    def __enter__(self) -> "ImuToImage":
        return self.open()

    def __exit__(self, exc_type, exc_value, traceback) -> None:
        self.close()
