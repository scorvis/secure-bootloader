import sys
import time
import struct
import serial

CHUNK_SIZE = 256

def main():
    if len(sys.argv) < 3:
        print("Usage: python3 tools/uart_flasher.py <PORT> <app_signed.bin>")
        print("Example: python3 tools/uart_flasher.py COM9 app_signed.bin")
        sys.exit(1)

    port = sys.argv[1]
    fw_path = sys.argv[2]

    with open(fw_path, "rb") as f:
        data = f.read()

    total_size = len(data)
    print(f"Firmware: {fw_path} ({total_size} bytes)")
    print(f"Opening {port} @ 115200 baud...")

    with serial.Serial(port, 115200, timeout=5) as ser:
        ser.reset_input_buffer()
        print("Press the B2 (black) RESET button on your NUCLEO-F446RE now...")

        # Wait until we see the bootloader startup banner
        while True:
            line = ser.readline().decode(errors="ignore").strip()
            if line:
                print(f"  < {line}")
            if "Bootloader started!" in line:
                break

        # Enter update mode
        ser.write(b"U")
        ser.flush()

        # Wait for "Update mode! Waiting for size..."
        line = ser.readline().decode(errors="ignore").strip()
        if line:
            print(f"  < {line}")

        # Send 4-byte little-endian size
        ser.write(struct.pack("<I", total_size))
        ser.flush()

        # Wait for erase ACK ('K')
        ack = ser.read(1)
        if ack != b"K":
            print(f"ERROR: Erase failed or timed out (got {ack!r})")
            sys.exit(1)
        print("Sector 5 erased. Flashing chunks...")

        # Send firmware in 256-byte chunks
        offset = 0
        while offset < total_size:
            chunk = data[offset : offset + CHUNK_SIZE]
            ser.write(chunk)
            ser.flush()

            ack = ser.read(1)
            if ack != b"K":
                print(f"\nERROR: Write failed at offset {offset} (got {ack!r})")
                sys.exit(1)

            offset += len(chunk)
            pct = (offset * 100) // total_size
            print(f"\r  Progress: {offset}/{total_size} bytes ({pct}%)", end="", flush=True)

        print("\nUpload complete! Waiting for bootloader verification...\n")

        # Print bootloader verification + app output
        end_time = time.time() + 3.0
        while time.time() < end_time:
            line = ser.readline().decode(errors="ignore").strip()
            if line:
                print(f"  < {line}")

if __name__ == "__main__":
    main()