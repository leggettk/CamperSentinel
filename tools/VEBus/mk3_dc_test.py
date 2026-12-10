
import serial
import time

from mk3_test import build_frame

PORT = "COM8"
BAUD_RATE = 2400

def decode_dc_info(payload):
    if len(payload) != 14:
        print("Invalid DC payload length")
        return

    if payload[4] != 0x0C:
        print("Not a DC information frame")
        return

    voltage = int.from_bytes(
        payload[5:7], "little"
    ) / 100.0

    inverter_current = int.from_bytes(
        payload[7:10], "little"
    ) / 10.0

    charger_current = int.from_bytes(
        payload[10:13], "little"
    ) / 10.0

    net_current = charger_current - inverter_current

    print("--- MultiPlus-II DC Telemetry ---")
    print(f"Battery voltage:  {voltage:.2f} V")
    print(f"Inverter current: {inverter_current:.1f} A")
    print(f"Charger current:  {charger_current:.1f} A")
    print(f"Net DC current:   {net_current:.1f} A")
    print(f"Net DC power:     {voltage * net_current:.1f} W")
    print(f"Inverter period:  {payload[13]}")

def decode_frames(data):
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

        if sum(frame) & 0xFF:
            print("Invalid checksum")
            offset += 1
            continue

        print("Valid frame:", frame.hex(" ").upper())
        print("Frame type:", hex(frame[1]))
        print("Checksum: OK")

        if frame[1] == 0x20:
            print("VE.Bus information frame")

            payload = frame[2:-1]

            decode_dc_info(payload)

        elif frame[1] == 0xFF:
            print("MK3 response:", chr(frame[2]))

        print()

        offset += frame_length


def main():
    with serial.Serial(
        PORT,
        BAUD_RATE,
        timeout=2
    ) as ser:

        print(f"Connected to {PORT}")

        time.sleep(0.5)
        ser.reset_input_buffer()

        # Request DC information
        request = build_frame("F", b"\x00")

        print("TX:", request.hex(" ").upper())

        ser.write(request)
        ser.flush()

        response = ser.read(128)

        if response:
            print("RX:", response.hex(" ").upper())
            print("Bytes received:", len(response))
            print()

            decode_frames(response)

        else:
            print("No response received")


if __name__ == "__main__":
    main()
