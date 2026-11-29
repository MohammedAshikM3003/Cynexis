"""
CYNEXIS Phase 5 — Local ONNX Speech-to-Text TCP Receiver
Listens on 0.0.0.0:8765 for framed 16 kHz, 16-bit mono PCM audio from ESP32,
transcribes utterances locally via ONNX Runtime (whisper-tiny.en quantized),
prints recognized text in the terminal, and returns the text to the client.
"""

import argparse
import os
import re
import socket
import struct
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Optional

import numpy as np
import onnxruntime as ort
from tokenizers import Tokenizer

PKT_AUDIO = 0x01
PKT_END = 0x02
HEADER_FMT = "<BI"  # uint8 type, uint32 little-endian payload_len
HEADER_SIZE = struct.calcsize(HEADER_FMT)
MAX_PAYLOAD_BYTES = 1024 * 1024  # 1 MB safety cap per packet
SAMPLE_RATE = 16000
FRAME_SAMPLES = 320
FRAME_BYTES = FRAME_SAMPLES * 2  # 640 bytes per 20 ms frame

DEFAULT_MODEL_DIR = Path(r"D:\Cynexis\AI Models\Whisper-ONNX\tiny.en")


def _mel_filters_slaney(sr: int = 16000, n_fft: int = 400, n_mels: int = 80) -> np.ndarray:
    def hz_to_mel(f):
        f_sp = 200.0 / 3.0
        mels = f / f_sp
        min_log_hz = 1000.0
        min_log_mel = min_log_hz / f_sp
        logstep = np.log(6.4) / 27.0
        return np.where(
            f >= min_log_hz,
            min_log_mel + np.log(np.maximum(f, 1e-12) / min_log_hz) / logstep,
            mels,
        )

    def mel_to_hz(m):
        f_sp = 200.0 / 3.0
        min_log_hz = 1000.0
        min_log_mel = min_log_hz / f_sp
        logstep = np.log(6.4) / 27.0
        return np.where(
            m >= min_log_mel,
            min_log_hz * np.exp(logstep * (m - min_log_mel)),
            f_sp * m,
        )

    all_freqs = np.linspace(0.0, sr / 2.0, n_fft // 2 + 1)
    m_pts = np.linspace(hz_to_mel(0.0), hz_to_mel(sr / 2.0), n_mels + 2)
    f_pts = mel_to_hz(m_pts)
    f_diff = f_pts[1:] - f_pts[:-1]
    slopes = f_pts[np.newaxis, :] - all_freqs[:, np.newaxis]
    down = -slopes[:, :-2] / f_diff[:-1]
    up = slopes[:, 2:] / f_diff[1:]
    fb = np.maximum(0.0, np.minimum(down, up))
    enorm = 2.0 / (f_pts[2 : n_mels + 2] - f_pts[:n_mels])
    fb *= enorm[np.newaxis, :]
    return fb.T.astype(np.float32)


class OnnxWhisperTinyEn:
    """Pure-NumPy + ONNX Runtime Whisper tiny.en inference (no torch/av/faster-whisper)."""

    DECODER_START_TOKEN = 50257
    NO_TIMESTAMPS_TOKEN = 50362
    EOS_TOKEN = 50256
    NUM_LAYERS = 4
    NUM_HEADS = 6
    HEAD_DIM = 64
    MAX_DECODE_TOKENS = 128

    def __init__(self, model_dir: Path = DEFAULT_MODEL_DIR, threads: int = 4):
        self.model_dir = Path(model_dir)
        enc_path = self.model_dir / "onnx" / "encoder_model_quantized.onnx"
        dec_path = self.model_dir / "onnx" / "decoder_model_merged_quantized.onnx"
        tok_path = self.model_dir / "tokenizer.json"

        for p in (enc_path, dec_path, tok_path):
            if not p.exists():
                raise FileNotFoundError(f"Missing ONNX Whisper file: {p}")

        opts = ort.SessionOptions()
        opts.intra_op_num_threads = threads
        opts.inter_op_num_threads = 1

        t0 = time.time()
        self.enc = ort.InferenceSession(str(enc_path), sess_options=opts, providers=["CPUExecutionProvider"])
        self.dec = ort.InferenceSession(str(dec_path), sess_options=opts, providers=["CPUExecutionProvider"])
        self.tok = Tokenizer.from_file(str(tok_path))
        self.dec_out_names = [o.name for o in self.dec.get_outputs()]

        self.mel_fb = _mel_filters_slaney()
        self.hann = np.hanning(401)[:-1].astype(np.float32)
        self.load_s = time.time() - t0
        self._infer_lock = threading.Lock()

    def _log_mel(self, audio_f32: np.ndarray) -> np.ndarray:
        if len(audio_f32) > 480000:
            audio_f32 = audio_f32[:480000]
        elif len(audio_f32) < 480000:
            audio_f32 = np.pad(audio_f32, (0, 480000 - len(audio_f32)))
        audio_f32 = np.pad(audio_f32, (200, 200), mode="reflect")
        frames = np.lib.stride_tricks.sliding_window_view(audio_f32, 400)[::160][:3000]
        stft = np.fft.rfft(frames * self.hann, axis=1)
        mag = (stft.real ** 2 + stft.imag ** 2).astype(np.float32)
        mel = self.mel_fb @ mag.T
        log_spec = np.log10(np.maximum(mel, 1e-10))
        log_spec = np.maximum(log_spec, log_spec.max() - 8.0)
        log_spec = (log_spec + 4.0) / 4.0
        return log_spec[np.newaxis, :, :].astype(np.float32)

    @staticmethod
    def _clean_text(raw: str) -> str:
        patterns = [
            (r"\b(using syntaxes|the using syntaxes)\b", "CYNEXIS"),
            (r"\b(syntaxes|synexis|sinexis|synecsis|sin axis|cynaxis|cinaxis|sin access|syn access|sign exies)\b", "CYNEXIS"),
        ]
        cleaned = raw.strip()
        for pat, repl in patterns:
            cleaned = re.sub(pat, repl, cleaned, flags=re.IGNORECASE)
        return cleaned

    def transcribe_pcm16(self, pcm_bytes: bytes) -> str:
        if len(pcm_bytes) < 2:
            return ""
        # Ensure even byte length for int16
        usable = len(pcm_bytes) - (len(pcm_bytes) % 2)
        audio_i16 = np.frombuffer(pcm_bytes[:usable], dtype="<i2")
        audio_f32 = audio_i16.astype(np.float32) / 32768.0

        with self._infer_lock:
            feats = self._log_mel(audio_f32)
            enc_out = self.enc.run(None, {"input_features": feats})[0]

            past = {}
            for i in range(self.NUM_LAYERS):
                empty = np.zeros((1, self.NUM_HEADS, 0, self.HEAD_DIM), dtype=np.float32)
                past[f"past_key_values.{i}.decoder.key"] = empty
                past[f"past_key_values.{i}.decoder.value"] = empty
                past[f"past_key_values.{i}.encoder.key"] = empty
                past[f"past_key_values.{i}.encoder.value"] = empty

            tokens = [self.DECODER_START_TOKEN, self.NO_TIMESTAMPS_TOKEN]
            cur_ids = np.array([tokens], dtype=np.int64)
            use_cache = np.array([False], dtype=bool)

            for step in range(self.MAX_DECODE_TOKENS):
                feeds = {
                    "input_ids": cur_ids,
                    "encoder_hidden_states": enc_out,
                    "use_cache_branch": use_cache,
                    **past,
                }
                outs = self.dec.run(self.dec_out_names, feeds)
                next_tok = int(np.argmax(outs[0][0, -1, :]))
                if next_tok == self.EOS_TOKEN:
                    break
                tokens.append(next_tok)
                cur_ids = np.array([[next_tok]], dtype=np.int64)
                if step == 0:
                    use_cache = np.array([True], dtype=bool)
                    for idx, name in enumerate(self.dec_out_names[1:]):
                        past[name.replace("present.", "past_key_values.")] = outs[idx + 1]
                else:
                    for idx, name in enumerate(self.dec_out_names[1:]):
                        if ".decoder." in name:
                            past[name.replace("present.", "past_key_values.")] = outs[idx + 1]

        raw_text = self.tok.decode(tokens[2:], skip_special_tokens=True)
        return self._clean_text(raw_text)


def handle_client(conn: socket.socket, addr, stt: OnnxWhisperTinyEn, executor: ThreadPoolExecutor):
    print(f"[RECEIVER] Client connected: {addr[0]}:{addr[1]}", flush=True)
    rx_buf = bytearray()
    utt_pcm = bytearray()
    send_lock = threading.Lock()
    utt_seq = 0

    def _transcribe_and_reply(seq_id: int, pcm_data: bytes):
        dur_s = len(pcm_data) / (SAMPLE_RATE * 2)
        frames = len(pcm_data) // FRAME_BYTES
        t0 = time.time()
        try:
            text = stt.transcribe_pcm16(pcm_data)
        except Exception as exc:
            print(f"[STT #{seq_id}] ERROR: {exc}", flush=True)
            text = ""
        dt = time.time() - t0
        print(
            f"[STT #{seq_id}] ({dur_s:.2f}s, {frames} frames, {dt:.2f}s infer) -> \"{text}\"",
            flush=True,
        )
        reply = (text + "\n").encode("utf-8", errors="replace")
        with send_lock:
            try:
                conn.sendall(reply)
            except OSError:
                pass

    try:
        while True:
            chunk = conn.recv(4096)
            if not chunk:
                # Client closed connection; transcribe any trailing unclosed utterance
                if len(utt_pcm) >= FRAME_BYTES:
                    utt_seq += 1
                    executor.submit(_transcribe_and_reply, utt_seq, bytes(utt_pcm))
                    utt_pcm.clear()
                break

            rx_buf.extend(chunk)

            # Parse all complete framed packets from rx_buf
            while len(rx_buf) >= HEADER_SIZE:
                pkt_type, payload_len = struct.unpack_from(HEADER_FMT, rx_buf, 0)
                if payload_len > MAX_PAYLOAD_BYTES:
                    print(f"[RECEIVER] Invalid payload_len={payload_len}, resetting connection", flush=True)
                    return
                total_len = HEADER_SIZE + payload_len
                if len(rx_buf) < total_len:
                    break  # Wait for remaining TCP bytes

                payload = bytes(rx_buf[HEADER_SIZE:total_len])
                del rx_buf[:total_len]

                if pkt_type == PKT_AUDIO:
                    utt_pcm.extend(payload)
                elif pkt_type == PKT_END:
                    if len(utt_pcm) > 0:
                        utt_seq += 1
                        pcm_copy = bytes(utt_pcm)
                        utt_pcm.clear()
                        executor.submit(_transcribe_and_reply, utt_seq, pcm_copy)
                    else:
                        with send_lock:
                            try:
                                conn.sendall(b"\n")
                            except OSError:
                                pass
                else:
                    print(f"[RECEIVER] Unknown packet type: 0x{pkt_type:02x}", flush=True)
    except (ConnectionResetError, OSError) as exc:
        print(f"[RECEIVER] Connection error ({addr[0]}:{addr[1]}): {exc}", flush=True)
    finally:
        try:
            conn.close()
        except OSError:
            pass
        print(f"[RECEIVER] Client disconnected: {addr[0]}:{addr[1]}", flush=True)


def run_server(host: str, port: int, model_dir: Path, threads: int):
    print(f"[INIT] Loading ONNX Whisper tiny.en from {model_dir} ...", flush=True)
    stt = OnnxWhisperTinyEn(model_dir=model_dir, threads=threads)
    print(f"[INIT] Model loaded in {stt.load_s:.2f}s", flush=True)

    executor = ThreadPoolExecutor(max_workers=1, thread_name_prefix="onnx_stt")
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((host, port))
    srv.listen(4)
    print(f"[RECEIVER] Listening on {host}:{port} (16 kHz mono int16 PCM)", flush=True)

    try:
        while True:
            conn, addr = srv.accept()
            t = threading.Thread(target=handle_client, args=(conn, addr, stt, executor), daemon=True)
            t.start()
    except KeyboardInterrupt:
        print("\n[RECEIVER] Shutting down.", flush=True)
    finally:
        srv.close()
        executor.shutdown(wait=False)


def main():
    parser = argparse.ArgumentParser(description="CYNEXIS ONNX Whisper TCP STT Receiver")
    parser.add_argument("--host", default="0.0.0.0", help="Bind host (default: 0.0.0.0)")
    parser.add_argument("--port", type=int, default=8765, help="Bind port (default: 8765)")
    parser.add_argument("--model-dir", type=Path, default=DEFAULT_MODEL_DIR, help="ONNX model directory")
    parser.add_argument("--threads", type=int, default=4, help="ONNX Runtime intra-op threads")
    args = parser.parse_args()
    run_server(args.host, args.port, args.model_dir, args.threads)


if __name__ == "__main__":
    main()

