"""Feed synthetic readings to the Dev board over USB Serial.

Dev sends them to S3 through the normal ESP-NOW path. S3 recognizes the
explicit simulation flag and sends a bounded test pulse for dry soil.
"""

import argparse
import re
import sys
import time

import serial

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
sys.stderr.reconfigure(encoding="utf-8", errors="replace")


def read_log(board: serial.Serial, deadline: float) -> list[str]:
    """Print Dev output and return complete lines received before the deadline."""
    lines = []
    while time.monotonic() < deadline:
        raw = board.readline()
        if not raw:
            continue
        line = raw.decode("utf-8", errors="replace").strip()
        if line:
            print(line, flush=True)
            lines.append(line)
    return lines


def send(board: serial.Serial, command: str) -> None:
    board.write((command + "\n").encode("ascii"))
    board.flush()


def phase(
    board: serial.Serial, command: str, seconds: float, until_pump=False
) -> list[str]:
    """Refresh the lease and optionally stop after the first positive command."""
    deadline = time.monotonic() + seconds
    lines = []
    while time.monotonic() < deadline:
        send(board, command)
        lines.extend(read_log(board, min(deadline, time.monotonic() + 5)))
        if until_pump and any(
            int(match.group(1)) > 0
            for line in lines
            if (match := re.search(r"\[Sensor\].*command=(\d+) ms", line))
        ):
            break
    return lines


def main() -> None:
    parser = argparse.ArgumentParser(description="Thử đường tưới ESP32 Dev và ESP32-S3")
    parser.add_argument("--port", default="COM8", help="Cổng USB của ESP32 Dev")
    parser.add_argument("--dry-seconds", type=float, default=60)
    parser.add_argument("--wet-seconds", type=float, default=22)
    args = parser.parse_args()
    if args.dry_seconds < 10 or args.wet_seconds < 10:
        parser.error("Mỗi pha cần ít nhất 10 giây cho chu kỳ đo.")

    positive_command = False
    try:
        with serial.Serial(args.port, 9600, timeout=0.2, write_timeout=2) as board:
            try:
                print("Đang chờ Dev khởi động...", flush=True)
                read_log(board, time.monotonic() + 2)
                print("Đất khô: 40°C, 20% không khí, 5% đất", flush=True)
                lines = phase(board, "SIM 40 20 5", args.dry_seconds, until_pump=True)
                positive_command = any(
                    int(match.group(1)) > 0
                    for line in lines
                    if (match := re.search(r"\[Sensor\].*command=(\d+) ms", line))
                )
                if not positive_command:
                    print("Hết thời gian chờ mà chưa có lệnh bật. Kiểm tra S3 và kênh ESP-NOW.")
                    return

                print("Gửi STOP để tắt bơm và xóa trạng thái tưới", flush=True)
                send(board, "SIM STOP")
                read_log(board, time.monotonic() + 2)

                print("Đất ướt: 25°C, 80% không khí, 95% đất", flush=True)
                phase(board, "SIM 25 80 95", args.wet_seconds)
            finally:
                send(board, "SIM STOP")
                read_log(board, time.monotonic() + 2)
    except serial.SerialException as error:
        parser.exit(1, f"Lỗi Serial {args.port}: {error}\n")
    except KeyboardInterrupt:
        print("\nĐã gửi STOP. Dev cũng tự thoát mô phỏng khi hết hạn 15 giây.")

    if not positive_command:
        print("Chưa thấy lệnh bơm dương. Kiểm tra ESP-NOW và firmware thử mới trên S3.")


if __name__ == "__main__":
    main()
