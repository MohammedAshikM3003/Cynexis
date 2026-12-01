import os
import re
import sys
import time
import serial

OUT_DIR = r"D:\Cynexis\Testing\Diagnostics\VA-3.5.7"
TARGET_BOOTS = 10
PORT = "COM5"
BAUD = 115200


def open_port():
    ser = serial.Serial()
    ser.port = PORT
    ser.baudrate = BAUD
    ser.timeout = 0.25
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    boot_num = 0
    current_buf = bytearray()
    in_boot = False
    saw_boot_done = False
    saw_wifi = False
    saw_post_wifi_sysmem = False
    boot_start_t = 0.0
    ser = None

    print(f"[LOGGER] Waiting for {TARGET_BOOTS} physical cold boots on {PORT}...", flush=True)

    # First, wait for initial port disconnect if already connected, or wait for boot banner
    while boot_num < TARGET_BOOTS:
        if ser is None:
            try:
                ser = open_port()
                print(f"[LOGGER] {PORT} opened.", flush=True)
            except Exception:
                time.sleep(0.25)
                continue

        try:
            chunk = ser.read(4096)
        except Exception as e:
            # Port disconnected (USB unplugged)
            if in_boot and len(current_buf) > 0:
                save_boot(boot_num, current_buf)
                current_buf.clear()
                in_boot = False
            try:
                ser.close()
            except Exception:
                pass
            ser = None
            print(f"[LOGGER] {PORT} disconnected ({type(e).__name__}); waiting for power-on...", flush=True)
            time.sleep(0.3)
            continue

        if chunk:
            current_buf.extend(chunk)
            text = current_buf.decode("utf-8", errors="replace")

            # Detect start of a new boot banner
            if not in_boot and "CYNEXIS ESP32 TOUCH DISPLAY SYSTEM" in text:
                boot_num += 1
                in_boot = True
                saw_boot_done = False
                saw_wifi = False
                saw_post_wifi_sysmem = False
                boot_start_t = time.time()
                print(f"[LOGGER] Boot {boot_num}/{TARGET_BOOTS} started...", flush=True)

            if in_boot:
                # Check if a second boot banner appeared before saving the previous one
                matches = [m.start() for m in re.finditer(r"CYNEXIS ESP32 TOUCH DISPLAY SYSTEM", text)]
                if len(matches) >= 2:
                    split_idx = matches[1]
                    prev_bytes = text[:split_idx].encode("utf-8", errors="replace")
                    save_boot(boot_num, prev_bytes)
                    boot_num += 1
                    current_buf = bytearray(text[split_idx:].encode("utf-8", errors="replace"))
                    saw_boot_done = False
                    saw_wifi = False
                    saw_post_wifi_sysmem = False
                    boot_start_t = time.time()
                    print(f"[LOGGER] Boot {boot_num}/{TARGET_BOOTS} started...", flush=True)
                    text = current_buf.decode("utf-8", errors="replace")

                if "[BOOT SCREEN] Animation sequence complete" in text:
                    saw_boot_done = True
                if "[TIME MANAGER] WiFi status: CONNECTED" in text:
                    saw_wifi = True
                    # Look for a [SYS MEM] line after WiFi CONNECTED
                    wifi_idx = text.find("[TIME MANAGER] WiFi status: CONNECTED")
                    if "[SYS MEM]" in text[wifi_idx:] and "[SYS PERF]" in text[wifi_idx:]:
                        saw_post_wifi_sysmem = True

                # Finish capturing this boot once boot done + WiFi + post-WiFi SYS MEM/PERF seen, or 30s timeout
                if (saw_boot_done and saw_wifi and saw_post_wifi_sysmem) or (time.time() - boot_start_t > 32.0):
                    save_boot(boot_num, current_buf)
                    current_buf.clear()
                    in_boot = False
                    print(f"[LOGGER] Boot {boot_num}/{TARGET_BOOTS} captured.", flush=True)
        else:
            if in_boot and (time.time() - boot_start_t > 32.0):
                save_boot(boot_num, current_buf)
                current_buf.clear()
                in_boot = False
                print(f"[LOGGER] Boot {boot_num}/{TARGET_BOOTS} captured (timeout).", flush=True)

    if ser is not None:
        try:
            ser.close()
        except Exception:
            pass
    print(f"[LOGGER] All {TARGET_BOOTS} cold boots captured successfully.", flush=True)


def save_boot(num, data):
    path = os.path.join(OUT_DIR, f"cold_boot_{num:02d}.log")
    with open(path, "wb") as f:
        f.write(bytes(data))


if __name__ == "__main__":
    main()

