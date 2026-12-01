import argparse
from collections import deque
import re
import sys
import time


def alert_beep():
    try:
        import winsound
        winsound.Beep(1200, 350)
    except Exception:
        print("\a", end="", flush=True)


class FailureDetector:
    def __init__(self):
        self.context = deque(maxlen=25)
        self.last_cum_ovf = None
        self.last_tx_fail = None
        self.wifi_ever_connected = False
        self.saw_boot_banner = False
        self.first_failure = None
        self.utterances_counted = 0
        self.suppressed_post_failure = 0
        self.serial_interrupted = False

    def feed_line(self, line: str, ts_str: str):
        self.context.append(f"[{ts_str}] {line}")

        if "CYNEXIS ESP32 TOUCH DISPLAY SYSTEM" in line:
            if self.saw_boot_banner and self.first_failure is None:
                self.first_failure = ("UNEXPECTED_REBOOT", ts_str, line)
            self.saw_boot_banner = True
        if "[TIME MANAGER] WiFi status: CONNECTED" in line:
            self.wifi_ever_connected = True

        if "[INMP441 VAD] SPEECH_START" in line:
            if self.first_failure is None:
                self.utterances_counted += 1
            else:
                self.suppressed_post_failure += 1

        if self.first_failure is None:
            if "[MIC] TCP connection reset (ring buffer full)" in line:
                self.first_failure = ("RING_BUFFER_OVERFLOW", ts_str, line)
            elif "[MIC] TCP connection reset (tx stall timeout)" in line:
                self.first_failure = ("TX_STALL_TIMEOUT", ts_str, line)
            elif "[MIC] TCP connection reset (" in line and "(mic disabled)" not in line:
                self.first_failure = ("UNEXPECTED_TCP_RESET", ts_str, line)
            elif self.wifi_ever_connected and "[TIME MANAGER] WiFi status: DISCONNECTED" in line:
                self.first_failure = ("UNEXPECTED_WIFI_DISCONNECT", ts_str, line)
            elif any(k in line for k in ("Guru Meditation", "Backtrace:", "assert failed", "abort()", "Task watchdog")):
                self.first_failure = ("CRASH_OR_WDT", ts_str, line)
            elif any(k in line for k in ("malloc failed", "[UI LC OOM]", "OOM")):
                self.first_failure = ("ALLOCATION_FAILURE", ts_str, line)
            else:
                m_ovf = re.search(r"\bcum_ovf=(\d+)", line)
                m_txf = re.search(r"\btx_fail=(\d+)", line)
                if m_ovf:
                    v = int(m_ovf.group(1))
                    if self.last_cum_ovf is not None and v > self.last_cum_ovf:
                        self.first_failure = ("RING_BUFFER_OVERFLOW_DELTA", ts_str, line)
                    self.last_cum_ovf = v
                if m_txf:
                    v = int(m_txf.group(1))
                    if self.last_tx_fail is not None and v > self.last_tx_fail and self.first_failure is None:
                        self.first_failure = ("TX_FAIL_DELTA", ts_str, line)
                    self.last_tx_fail = v

        return self.first_failure


def run_replay(path: str):
    det = FailureDetector()
    with open(path, "rb") as f:
        lines = f.read().decode("utf-8", errors="replace").splitlines()
    for idx, ln in enumerate(lines, 1):
        was_latched = det.first_failure is not None
        hit = det.feed_line(ln, f"line:{idx:04d}")
        if hit and not was_latched:
            kind, ts, trig = hit
            print(f"=== FIRST UNEXPECTED FAILURE DETECTED ({path}) ===")
            print(f"Type: {kind} | At: {ts} | Counted utts before failure: {det.utterances_counted}")
            print(f"Trigger: {trig}")
            print("--- Preceding Context ---")
            for c in list(det.context)[-10:]:
                print(" ", c)
    if det.first_failure is None:
        print(f"NO unexpected failure detected in {path} ({len(lines)} lines, utts={det.utterances_counted}).")
    elif det.suppressed_post_failure > 0:
        print(f"Post-failure utterances suppressed by latch: {det.suppressed_post_failure}")
    return 0


def open_serial_no_reset(port: str, baud: int):
    import serial
    ser = serial.Serial()
    ser.port = port
    ser.baudrate = baud
    ser.timeout = 0.2
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def run_live(port: str, baud: int, out_path: str):
    det = FailureDetector()
    ser = None
    alerted = False
    buf = ""
    print(f"[MONITOR] Live monitoring {port} @ {baud} -> {out_path}", flush=True)
    try:
        with open(out_path, "ab") as f:
            while True:
                if ser is None:
                    try:
                        ser = open_serial_no_reset(port, baud)
                        print(f"[MONITOR] {port} opened (no DTR/RTS reset).", flush=True)
                    except Exception as exc:
                        det.serial_interrupted = True
                        time.sleep(0.5)
                        continue
                try:
                    chunk = ser.read(4096)
                except Exception as exc:
                    det.serial_interrupted = True
                    msg = f"\n[MONITOR] SerialException ({type(exc).__name__}); reconnecting without reset...\n"
                    print(msg, flush=True)
                    f.write(msg.encode("utf-8"))
                    f.flush()
                    try:
                        ser.close()
                    except Exception:
                        pass
                    ser = None
                    time.sleep(0.5)
                    continue

                if not chunk:
                    continue
                f.write(chunk)
                f.flush()
                buf += chunk.decode("utf-8", errors="replace")
                while "\n" in buf:
                    ln, buf = buf.split("\n", 1)
                    ln = ln.rstrip("\r")
                    ts = time.strftime("%H:%M:%S")
                    was_latched = det.first_failure is not None
                    hit = det.feed_line(ln, ts)
                    if hit and not was_latched and not alerted:
                        alerted = True
                        alert_beep()
                        kind, hts, trig = hit
                        print("\n" + "=" * 64, flush=True)
                        print(f"[ALERT] FIRST UNEXPECTED FAILURE: {kind} at {hts}", flush=True)
                        print(f"[ALERT] STOP SPEAKING IMMEDIATELY! Preserve pktmon & receiver.", flush=True)
                        print(f"[ALERT] Utterances counted before failure: {det.utterances_counted}", flush=True)
                        print(f"[ALERT] Trigger: {trig}", flush=True)
                        print("--- Preceding Context ---", flush=True)
                        for c in list(det.context)[-12:]:
                            print(" ", c, flush=True)
                        print("=" * 64 + "\n", flush=True)
    except KeyboardInterrupt:
        print(f"[MONITOR] Stopped by user. interrupted={det.serial_interrupted} latched={det.first_failure is not None}", flush=True)
    finally:
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass


def main():
    ap = argparse.ArgumentParser(description="CYNEXIS VA-3.5.12 First-Failure Serial Monitor")
    ap.add_argument("--replay", help="Replay a recorded serial log for offline verification")
    ap.add_argument("--port", default="COM5")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--out", default="live_serial.log")
    args = ap.parse_args()
    if args.replay:
        sys.exit(run_replay(args.replay))
    run_live(args.port, args.baud, args.out)


if __name__ == "__main__":
    main()
