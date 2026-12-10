
import serial
import time

from mk3_test import build_frame

PORT = "COM8"
BAUD_RATE = 2400



def decode_ac_info(payload):
    if len(payload) < 14:
        print("Invalid AC payload length")
        return

    if payload[4] != 0x08:
        print("Unexpected phase information")
        return

    states = {
        0x00: "Down",
        0x01: "Startup",
        0x02: "Off",
        0x03: "Slave",
        0x04: "Inverting - Full",
        0x05: "Inverting - Half",
        0x06: "Inverting - AES",
        0x07: "PowerAssist",
        0x08: "Bypass",
        0x09: "Charging"
    }

    bf_factor = payload[0]
    inverter_factor = payload[1]
    state = payload[3]

    mains_voltage = int.from_bytes(
        payload[5:7], "little"
    ) / 100.0

    mains_current = int.from_bytes(
        payload[7:9], "little", signed=True
    ) / 100.0 * bf_factor

    output_voltage = int.from_bytes(
        payload[9:11], "little"
    ) / 100.0

    output_current = int.from_bytes(
        payload[11:13], "little", signed=True
    ) / 100.0 * inverter_factor

    mains_power = mains_voltage * mains_current
    output_power = output_voltage * output_current

    # Provisional AC input detection.
    if mains_voltage < 10:
        shore_status = "Absent"
    elif 104 <= mains_voltage <= 132:
        shore_status = "Voltage in range"
    else:
        shore_status = "Voltage out of range"

    print("--- MultiPlus-II AC Telemetry ---")
    print(f"AC input voltage:  {mains_voltage:.2f} V")
    print(f"AC input current:  {mains_current:.2f} A")
    print(f"AC input power:    {mains_power:.1f} VA")
    print(f"AC output voltage: {output_voltage:.2f} V")
    print(f"AC output current: {output_current:.2f} A")
    print(f"AC output power:   {output_power:.1f} VA")
    print(f"Inverter state:    {states.get(state, 'Unknown')}")
    print(f"Shore power:       {shore_status}")
    print(f"Mains period raw:  {payload[13]}")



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
        print("Checksum: OK")

        if frame[1] == 0x20:
            payload = frame[2:-1]

            if len(payload) >= 14 and payload[4] != 0x0C:
                decode_ac_info(payload)
            else:
                print("Unexpected information frame")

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

        # Request AC L1 information
        request = build_frame("F", b"\x01")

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
