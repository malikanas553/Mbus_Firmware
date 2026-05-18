import serial
import time
import argparse

def build_long_frame(energy_wh, mode="standard"):
    # Payload: C (08), A (01), CI (72), DIF (04), VIF (03)
    payload = bytearray([0x08, 0x01, 0x72, 0x04, 0x03])
    # Pack 32-bit energy value into 4 bytes (little endian)
    payload.extend(energy_wh.to_bytes(4, 'little'))
    
    length = len(payload) # 9
    
    if mode == "bad_length":
        # Simulate invalid frame format by writing mismatched lengths L1 != L2 (e.g. 9 and 99)
        header = bytearray([0x68, length, 99, 0x68])
    else:
        header = bytearray([0x68, length, length, 0x68])
        
    checksum = sum(payload) & 0xFF
    if mode == "bad_checksum":
        # Simulate corrupt checksum (make it invalid)
        checksum = (checksum + 1) & 0xFF
        
    footer = bytearray([checksum, 0x16])
    return bytes(header + payload + footer)

def main():
    parser = argparse.ArgumentParser(description="M-Bus Meter Emulator (Slave)")
    parser.add_argument("--port", type=str, required=True, help="Serial port (e.g., COM3 on Windows, /dev/ttyUSB0 on Linux)")
    parser.add_argument("--baudrate", type=int, default=2400, help="Baudrate (default 2400)")
    parser.add_argument("--energy", type=int, default=123456, help="Mock energy value in Wh (default 123456)")
    parser.add_argument("--mode", type=str, choices=["standard", "bad_checksum", "bad_length", "byte_timeout", "frame_timeout"], default="standard",
                        help="Response mode to test master recovery (default 'standard')")
    args = parser.parse_args()

    # Prompt user interactively on startup to customize the response
    print("\n=============================================")
    print("      M-BUS METER EMULATOR (SLAVE) CONFIG")
    print("=============================================")
    try:
        val = input(f"Enter Energy in Wh (default {args.energy}): ").strip()
        if val:
            args.energy = int(val)
    except ValueError:
        print("Invalid entry. Using default energy.")
        
    print("\nChoose Test Mode:")
    print("1. Standard (Valid M-Bus frame)")
    print("2. Bad Checksum (Simulates line noise / corrupted payload)")
    print("3. Bad Length (Simulates malformed packet header)")
    print("4. Byte Timeout (Simulates >20ms delay mid-frame)")
    print("5. Frame Timeout (Simulates >350ms delay before response)")
    try:
        choice = input("Enter choice 1-5 (default 1): ").strip()
        if choice == "2":
            args.mode = "bad_checksum"
        elif choice == "3":
            args.mode = "bad_length"
        elif choice == "4":
            args.mode = "byte_timeout"
        elif choice == "5":
            args.mode = "frame_timeout"
    except Exception:
        pass
    print("=============================================\n")

    try:
        # M-Bus requires Even Parity, 1 Stop Bit, 8 Data Bits
        ser = serial.Serial(
            port=args.port,
            baudrate=args.baudrate,
            parity=serial.PARITY_EVEN,
            stopbits=serial.STOPBITS_ONE,
            bytesize=serial.EIGHTBITS,
            timeout=0.1
        )
        print(f"Emulator active on {args.port} at {args.baudrate} 8E1.")
        print(f"Responding with Energy = {args.energy} Wh ({args.energy/1000:.3f} kWh) in '{args.mode}' mode.\n")
    except Exception as e:
        print(f"Error opening serial port {args.port}: {e}")
        return

    # Master Requests (From Assessment PDF)
    REQ_INIT = bytes([0x10, 0x40, 0x01, 0x41, 0x16])
    REQ_DATA = bytes([0x10, 0x5B, 0x01, 0x5C, 0x16])

    # Slave Responses (From Assessment PDF)
    RESP_ACK = bytes([0xE5])

    buffer = bytearray()
    text_buffer = bytearray()

    try:
        while True:
            if ser.in_waiting > 0:
                data = ser.read(ser.in_waiting)
                
                # Check if it is a plain-text ASCII log message from the master
                if len(data) > 0 and all(32 <= b <= 126 or b in [10, 13, 9] for b in data):
                    text_buffer.extend(data)
                    if b'\n' in text_buffer:
                        lines = text_buffer.split(b'\n')
                        for line in lines[:-1]:
                            decoded = line.decode('utf-8', errors='ignore').strip()
                            if decoded:
                                print(f"\033[94m[Master Log] {decoded}\033[0m")
                        text_buffer = bytearray(lines[-1])
                    continue
                
                buffer.extend(data)
                
                # Check for Initialize Communication Request
                if REQ_INIT in buffer:
                    rx_hex = " ".join([f"{b:02X}" for b in REQ_INIT])
                    tx_hex = " ".join([f"{b:02X}" for b in RESP_ACK])
                    print(f"\033[92m[INIT] Rx: {rx_hex} -> Tx: {tx_hex} (ACK)\033[0m")
                    ser.write(RESP_ACK)
                    buffer.clear()
                    
                # Check for Data Request
                elif REQ_DATA in buffer:
                    rx_hex = " ".join([f"{b:02X}" for b in REQ_DATA])
                    
                    if args.mode == "byte_timeout":
                        resp_long = build_long_frame(args.energy, "standard")
                        tx_hex = " ".join([f"{b:02X}" for b in resp_long])
                        print(f"\033[92m[REQ_DATA - BYTE TIMEOUT] Rx: {rx_hex} -> Tx: {tx_hex} (with 50ms mid-frame delay)\033[0m")
                        # Send first 4 header bytes
                        ser.write(resp_long[:4])
                        # Sleep 50ms (which is > 20ms STM32 inter-byte timeout)
                        time.sleep(0.05)
                        # Send the rest of the frame
                        ser.write(resp_long[4:])
                    elif args.mode == "frame_timeout":
                        resp_long = build_long_frame(args.energy, "standard")
                        tx_hex = " ".join([f"{b:02X}" for b in resp_long])
                        print(f"\033[92m[REQ_DATA - FRAME TIMEOUT] Rx: {rx_hex} -> Tx: {tx_hex} (with 400ms response delay)\033[0m")
                        # Sleep 400ms (which is > 350ms STM32 response timeout)
                        time.sleep(0.40)
                        ser.write(resp_long)
                    else:
                        resp_long = build_long_frame(args.energy, args.mode)
                        tx_hex = " ".join([f"{b:02X}" for b in resp_long])
                        print(f"\033[92m[REQ_DATA] Rx: {rx_hex} -> Tx: {tx_hex} (Energy = {args.energy} Wh, Mode = {args.mode})\033[0m")
                        ser.write(resp_long)
                        
                    buffer.clear()
                    
                # Prevent buffer from growing infinitely if garbage is received
                if len(buffer) > 256:
                    buffer = buffer[-128:]
            else:
                time.sleep(0.01)

    except KeyboardInterrupt:
        print("\nExiting Meter Emulator...")
    finally:
        if 'ser' in locals() and ser.is_open:
            ser.close()

if __name__ == "__main__":
    main()
