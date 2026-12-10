
import serial
import time
from datetime import datetime

from mk3_test import build_frame
from mk3_dc_test import decode_dc_info
from mk3_ac_test import decode_ac_info

PORT = "COM8"
BAUD_RATE = 2400
POLL_INTERVAL = 2.0


def read_frame(ser, deadline):
    while time.monotonic() < deadline:
        header = ser.read(1)

        if not header:
            continue

        length = header[0]

        if length < 2 or length > 64:
            continue

        body = ser.read(length + 1)

        if len(body) != length + 1:
            return None

        frame = header + body

        if sum(frame) & 0xFF:
            print("Invalid checksum")
            continue

        return frame

    return None


def request_info(ser, request_type, expected_phase):
    request = build_frame(
        "F", bytes([request_type])
    )

    ser.write(request)
    ser.flush()

    deadline = time.monotonic() + 1.0

    while time.monotonic() < deadline:
        frame = read_frame(ser, deadline)

        if frame is None:
            break

        # Ignore MK3 version broadcasts.
        if frame[1] != 0x20:
            continue

        payload = frame[2:-1]

        if len(payload) != 14:
            continue

        if payload[4] == expected_phase:
            return payload

    return None


def main():
    with serial.Serial(
        PORT,
        BAUD_RATE,
        timeout=0.2
    ) as ser:

        print(f"Connected to {PORT}")
        print("MultiPlus-II continuous monitor")
        print("Press Ctrl+C to stop")

        time.sleep(0.5)
        ser.reset_input_buffer()

        try:
            while True:
                start = time.monotonic()

                print("\n" + "=" * 45)
                print(datetime.now().strftime(
                    "%Y-%m-%d %H:%M:%S"
                ))
                print("=" * 45)

                dc = request_info(ser, 0x00, 0x0C)

                if dc is not None:
                    decode_dc_info(dc)
                else:
                    print("DC telemetry unavailable")

                print()

                ac = request_info(ser, 0x01, 0x08)

                if ac is not None:
                    decode_ac_info(ac)
                else:
                    print("AC telemetry unavailable")
                    print("Shore power: Unknown")

                elapsed = time.monotonic() - start

                time.sleep(
                    max(0, POLL_INTERVAL - elapsed)
                )

        except KeyboardInterrupt:
            print("\nMonitor stopped")


if __name__ == "__main__":
    main()
