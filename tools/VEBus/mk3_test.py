
import serial
import time

PORT = "COM8"
BAUD_RATE = 2400


def build_frame(command, data=b""):
    payload = b"\xFF" + command.encode("ascii") + data
    frame = bytes([len(payload)]) + payload
    checksum = (-sum(frame)) & 0xFF

    return frame + bytes([checksum])


def decode_frames(data):
    frames = []
    offset = 0

    while offset < len(data):
        payload_length = data[offset]
        frame_length = payload_length + 2

        if payload_length < 2:
            offset += 1
            continue

        if offset + frame_length > len(data):
            print("Incomplete frame")
            break

        frame = data[offset:offset + frame_length]

        if frame[1] != 0xFF:
            print("Invalid frame identifier")
            offset += 1
            continue

        if sum(frame) & 0xFF:
            print("Invalid checksum")
            offset += 1
            continue

        command = chr(frame[2])
        payload = frame[3:-1]

        frames.append((command, payload))

        print("Valid frame:", frame.hex(" ").upper())
        print("Command:", command)
        print("Payload:", payload.hex(" ").upper())
        print("Checksum: OK")
        print()

        offset += frame_length

    return frames


def main():
    with serial.Serial(
        port=PORT,
        baudrate=BAUD_RATE,
        bytesize=serial.EIGHTBITS,
        parity=serial.PARITY_NONE,
        stopbits=serial.STOPBITS_ONE,
        timeout=2
    ) as ser:

        print(f"Connected to {PORT}")

        time.sleep(0.5)
        ser.reset_input_buffer()

        # Request MK3 firmware version
        request = build_frame("V")

        print("TX:", request.hex(" ").upper())

        ser.write(request)
        ser.flush()

        response = ser.read(128)

        if response:
            print("RX:", response.hex(" ").upper())
            print("Bytes received:", len(response))
            print()

            frames = decode_frames(response)

            print("Valid frames received:", len(frames))

        else:
            print("No response received")


if __name__ == "__main__":
    main()
