import os
import sys
import time
import serial

PORT = "COM5"
BAUD = 115200


def open_port():
    ser = serial.Serial()
    ser.port = PORT
    ser.baudrate = BAUD
    ser.timeout = 0.2
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def main():
    out_path = sys.argv[1]
    stop_flag = sys.argv[2]
    if os.path.exists(stop_flag):
        os.remove(stop_flag)

    ser = None
    total_bytes = 0
    print(f"[CAPTURE] Logging {PORT} -> {out_path}", flush=True)
    with open(out_path, "wb") as f:
        while not os.path.exists(stop_flag):
            if ser is None:
                try:
                    ser = open_port()
                    print(f"[CAPTURE] {PORT} opened.", flush=True)
                except Exception:
                    time.sleep(0.2)
                    continue
            try:
                chunk = ser.read(4096)
                if chunk:
                    f.write(chunk)
                    f.flush()
                    total_bytes += len(chunk)
            except Exception as e:
                try:
                    ser.close()
                except Exception:
                    pass
                ser = None
                print(f"[CAPTURE] {PORT} disconnected ({type(e).__name__}); waiting...", flush=True)
                time.sleep(0.25)

    if ser is not None:
        try:
            ser.close()
        except Exception:
            pass
    print(f"[CAPTURE] Stopped cleanly. Total bytes={total_bytes}", flush=True)


if __name__ == "__main__":
    main()

