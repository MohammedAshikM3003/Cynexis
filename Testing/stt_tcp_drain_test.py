r"""
CYNEXIS VA-3.4.1 — Minimal Standalone TCP Drain Receiver (Stdlib Only)
Accepts binary audio framing on :8765 and VA-3 v1 event connections on :8766
without invoking Whisper, Ollama, IntentEngine, TTS, or robot actions.

Original assistant restore command:
  D:\Cynexis\.venv\Scripts\python.exe D:\Cynexis\scripts\stt_onnx_receiver.py --port 8765 --event-port 8766 --assistant
"""

import argparse
from collections import deque
import json
import socket
import struct
import threading
import time

PKT_AUDIO = 0x01
PKT_END = 0x02
PKT_CANCEL = 0x03
HEADER_FMT = "<BI"
HEADER_SIZE = struct.calcsize(HEADER_FMT)
MAX_PAYLOAD_BYTES = 1024 * 1024
MAX_UTT_BYTES = 16000 * 2 * 30
FRAME_BYTES = 640
EVENT_PROTOCOL_VERSION = 1


class DrainEventBus:
    """Minimal non-blocking VA-3 v1 event server for Display compatibility."""

    def __init__(self, host: str = "0.0.0.0", port: int = 8766):
        self.host = host
        self.port = port
        self.sid = int(time.time()) & 0x7FFFFFFF
        self._rid_lock = threading.Lock()
        self._next_rid = 0
        self._lock = threading.Lock()
        self._clients: dict[socket.socket, deque[bytes]] = {}
        self._stop = threading.Event()
        self._wake = threading.Event()
        self._srv = None

    def next_rid(self) -> int:
        with self._rid_lock:
            self._next_rid += 1
            return self._next_rid

    def start(self) -> int:
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind((self.host, self.port))
        srv.listen(4)
        srv.settimeout(0.2)
        self._srv = srv
        self.port = srv.getsockname()[1]
        threading.Thread(target=self._accept_loop, daemon=True, name="drain_evt_accept").start()
        threading.Thread(target=self._writer_loop, daemon=True, name="drain_evt_write").start()
        print(f"[DRAIN EVT] Listening on {self.host}:{self.port} (VA-3 v{EVENT_PROTOCOL_VERSION})", flush=True)
        return self.port

    def stop(self):
        self._stop.set()
        self._wake.set()
        if self._srv is not None:
            try:
                self._srv.close()
            except OSError:
                pass
        with self._lock:
            for c in list(self._clients.keys()):
                try:
                    c.close()
                except OSError:
                    pass
            self._clients.clear()

    def publish(self, event_type: str, rid: int = 0, state: str = "", text: str = ""):
        payload = {"v": EVENT_PROTOCOL_VERSION, "type": event_type, "sid": self.sid, "rid": rid}
        if state:
            payload["state"] = state
        if text:
            payload["text"] = text
        line = (json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8", errors="replace")
        with self._lock:
            for q in self._clients.values():
                q.append(line)
        self._wake.set()

    def _accept_loop(self):
        while not self._stop.is_set() and self._srv is not None:
            try:
                conn, addr = self._srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            try:
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                conn.settimeout(0.5)
            except OSError:
                pass
            hello = json.dumps({
                "v": EVENT_PROTOCOL_VERSION,
                "type": "BACKEND_CONNECTED",
                "sid": self.sid,
                "rid": 0,
                "state": "LISTENING",
            }).encode("utf-8") + b"\n"
            with self._lock:
                q: deque[bytes] = deque(maxlen=32)
                q.append(hello)
                self._clients[conn] = q
            self._wake.set()
            print(f"[DRAIN EVT] Display connected: {addr[0]}:{addr[1]}", flush=True)

    def _writer_loop(self):
        while not self._stop.is_set():
            self._wake.wait(timeout=0.25)
            self._wake.clear()
            while True:
                item = None
                with self._lock:
                    for conn, q in list(self._clients.items()):
                        if q:
                            item = (conn, q.popleft())
                            break
                if item is None:
                    break
                conn, line = item
                try:
                    conn.sendall(line)
                except OSError:
                    with self._lock:
                        self._clients.pop(conn, None)
                    try:
                        conn.close()
                    except OSError:
                        pass
                    print("[DRAIN EVT] Display disconnected", flush=True)


def handle_audio_client(conn: socket.socket, addr, event_bus: DrainEventBus):
    conn_mono = time.monotonic()
    print(f"[DRAIN] Client connected: {addr[0]}:{addr[1]} (t={conn_mono:.3f})", flush=True)
    rx_buf = bytearray()
    total_rx_bytes = 0
    utt_bytes = 0
    utt_audio_pkts = 0
    utt_capped = False
    max_recv_ms = 0.0
    max_gap_ms = 0.0
    last_pkt_mono = None
    sock_err = None

    def _reset_utt():
        nonlocal utt_bytes, utt_audio_pkts, utt_capped, max_gap_ms, last_pkt_mono
        utt_bytes = 0
        utt_audio_pkts = 0
        utt_capped = False
        max_gap_ms = 0.0
        last_pkt_mono = None

    try:
        while True:
            t_r0 = time.monotonic()
            chunk = conn.recv(4096)
            recv_ms = (time.monotonic() - t_r0) * 1000.0
            if recv_ms > max_recv_ms:
                max_recv_ms = recv_ms

            if not chunk:
                if utt_bytes > 0 or len(rx_buf) > 0:
                    print(
                        f"[DRAIN] Unexpected EOF ({addr[0]}:{addr[1]}): "
                        f"discarded_utt={utt_bytes}B, rx_rem={len(rx_buf)}B, max_recv_ms={max_recv_ms:.2f}",
                        flush=True,
                    )
                break

            total_rx_bytes += len(chunk)
            rx_buf.extend(chunk)

            while len(rx_buf) >= HEADER_SIZE:
                pkt_type, payload_len = struct.unpack_from(HEADER_FMT, rx_buf, 0)
                if payload_len > MAX_PAYLOAD_BYTES:
                    print(f"[DRAIN] Invalid payload_len={payload_len}, closing", flush=True)
                    return
                total_len = HEADER_SIZE + payload_len
                if len(rx_buf) < total_len:
                    break

                del rx_buf[:HEADER_SIZE]
                del rx_buf[:payload_len]  # Continuous drain: discard payload immediately
                now_mono = time.monotonic()
                if last_pkt_mono is not None:
                    gap_ms = (now_mono - last_pkt_mono) * 1000.0
                    if gap_ms > max_gap_ms:
                        max_gap_ms = gap_ms
                last_pkt_mono = now_mono

                if pkt_type == PKT_AUDIO:
                    utt_audio_pkts += 1
                    if utt_bytes + payload_len <= MAX_UTT_BYTES:
                        utt_bytes += payload_len
                    elif not utt_capped:
                        utt_capped = True
                        utt_bytes = MAX_UTT_BYTES
                elif pkt_type == PKT_CANCEL:
                    rid = event_bus.next_rid()
                    event_bus.publish("REQUEST_CANCELLED", rid=rid)
                    print(
                        f"[DRAIN] CANCEL (t={now_mono:.3f}, rid={rid}, discarded={utt_bytes}B, "
                        f"pkts={utt_audio_pkts}, max_gap_ms={max_gap_ms:.2f})",
                        flush=True,
                    )
                    _reset_utt()
                elif pkt_type == PKT_END:
                    rid = event_bus.next_rid()
                    frames = utt_bytes // FRAME_BYTES
                    t_ack0 = time.monotonic()
                    try:
                        conn.sendall(b"OK\n")
                        ack_ms = (time.monotonic() - t_ack0) * 1000.0
                    except OSError as exc:
                        sock_err = str(exc)
                        ack_ms = -1.0

                    # Diagnostic acknowledgement events (NOT AI responses)
                    event_bus.publish(
                        "USER_TRANSCRIPT",
                        rid=rid,
                        text=f"[DIAG] Drained {frames} frames ({utt_bytes}B)",
                    )
                    event_bus.publish(
                        "ASSISTANT_RESPONSE",
                        rid=rid,
                        text=f"[DIAG ACK] OK (pkts={utt_audio_pkts}, max_gap={max_gap_ms:.1f}ms)",
                    )
                    print(
                        f"[DRAIN] END (t={now_mono:.3f}, rid={rid}, pkts={utt_audio_pkts}, "
                        f"frames={frames}, bytes={utt_bytes}, max_gap_ms={max_gap_ms:.2f}, "
                        f"max_recv_ms={max_recv_ms:.2f}, ack_ms={ack_ms:.2f})",
                        flush=True,
                    )
                    _reset_utt()
                else:
                    print(f"[DRAIN] Unknown pkt_type=0x{pkt_type:02x}", flush=True)
    except OSError as exc:
        sock_err = str(exc)
    finally:
        try:
            conn.close()
        except OSError:
            pass
        print(
            f"[DRAIN] Client disconnected: {addr[0]}:{addr[1]} "
            f"(total_rx={total_rx_bytes}B, max_recv_ms={max_recv_ms:.2f}, err={sock_err})",
            flush=True,
        )


def run_drain_server(host: str = "0.0.0.0", port: int = 8765, event_port: int = 8766):
    event_bus = DrainEventBus(host=host, port=event_port)
    event_bus.start()
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((host, port))
    srv.listen(4)
    print(f"[DRAIN] Audio listener active on {host}:{port} (drain-only, NO Whisper/Ollama)", flush=True)
    try:
        while True:
            conn, addr = srv.accept()
            threading.Thread(
                target=handle_audio_client,
                args=(conn, addr, event_bus),
                daemon=True,
            ).start()
    except KeyboardInterrupt:
        print("\n[DRAIN] Shutting down.", flush=True)
    finally:
        event_bus.stop()
        srv.close()


def main():
    parser = argparse.ArgumentParser(description="CYNEXIS VA-3.4.1 Minimal TCP Drain Receiver")
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--event-port", type=int, default=8766)
    args = parser.parse_args()
    run_drain_server(args.host, args.port, args.event_port)


if __name__ == "__main__":
    main()
