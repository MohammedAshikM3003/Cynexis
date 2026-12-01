"""
CYNEXIS Phase 5 — Local ONNX Speech-to-Text TCP Receiver
Listens on 0.0.0.0:8765 for framed 16 kHz, 16-bit mono PCM audio from ESP32,
transcribes utterances locally via ONNX Runtime (whisper-tiny.en quantized),
prints recognized text in the terminal, and returns the text to the client.
"""

import argparse
import ast
import asyncio
from collections import deque
from datetime import datetime
import json
import operator
import os
import re
import socket
import struct
import sys
import threading
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Optional

PROJECT_ROOT = Path(__file__).resolve().parent.parent
if str(PROJECT_ROOT) not in sys.path:
    sys.path.insert(0, str(PROJECT_ROOT))

import numpy as np
import onnxruntime as ort
from tokenizers import Tokenizer

PKT_AUDIO = 0x01
PKT_END = 0x02
PKT_CANCEL = 0x03
HEADER_FMT = "<BI"  # uint8 type, uint32 little-endian payload_len
HEADER_SIZE = struct.calcsize(HEADER_FMT)
MAX_PAYLOAD_BYTES = 1024 * 1024  # 1 MB safety cap per packet
MAX_UTT_BYTES = 16000 * 2 * 30   # 30 s max buffered utterance (960,000 bytes)
MAX_PENDING_REQUESTS = 4         # Max queued/in-flight requests per connection
DEFAULT_EVENT_PORT = 8766        # VA-3 independent reliable TCP event channel
EVENT_PROTOCOL_VERSION = 1
MAX_EVENT_LINE_BYTES = 2048      # Bounded JSON line size for ESP32 safety
SAMPLE_RATE = 16000
FRAME_SAMPLES = 320
FRAME_BYTES = FRAME_SAMPLES * 2  # 640 bytes per 20 ms frame

DEFAULT_MODEL_DIR = Path(r"D:\Cynexis\AI Models\Whisper-ONNX\tiny.en")
DEFAULT_ASSISTANT_URL = "http://127.0.0.1:8000/api/conversation/text"

_NON_SPEECH_TAG_RE = re.compile(r"(\[[^\]]+\]|\([^)]+\))")
_KNOWN_NON_SPEECH_LOWER = {
    "blank_audio",
    "inaudible",
    "music",
    "bright music",
    "music playing",
    "noise",
    "clap",
    "clapping",
    "applause",
    "sigh",
    "silence",
    "speaking in foreign language",
}


def normalize_and_filter_transcript(text: str) -> tuple[str, bool]:
    """
    Normalize whitespace and filter Whisper non-speech markers
    (e.g. [BLANK_AUDIO], [INAUDIBLE], (bright music), [music], [noise],
    [speaking in foreign language], (speaking in foreign language)).
    Returns (cleaned_text, is_non_speech).
    """
    normalized = " ".join((text or "").split()).strip()
    if not normalized:
        return "", True
    stripped = _NON_SPEECH_TAG_RE.sub(" ", normalized)
    meaningful = " ".join(stripped.split()).strip(" .!?,;:-")
    if not meaningful or meaningful.lower() in _KNOWN_NON_SPEECH_LOWER:
        return "", True
    return " ".join(stripped.split()).strip(), False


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
    MAX_DECODE_TOKENS = 64
    SILENCE_RMS_THRESHOLD = 30.0  # int16 PCM RMS (~7,680 in 24-bit; quiet speech is >39)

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
            (r"\b(using syntaxes|the using syntaxes|signex is|so next is|so,\s*nexus)\b", "CYNEXIS"),
            (
                r"\b(syntaxes|synexis|synaxis|synaxes|sinexis|synecsis|"
                r"signexes|signexis|signexus|signex|cyinexis|9xs|nexes|"
                r"sin axis|sun axis|sign axis|cynaxis|cinaxis|cinexis|"
                r"sin access|syn access|sign exies)\b",
                "CYNEXIS",
            ),
        ]
        cleaned = raw.strip()
        for pat, repl in patterns:
            cleaned = re.sub(pat, repl, cleaned, flags=re.IGNORECASE)
        return cleaned

    @staticmethod
    def _has_repetition_loop(gen_tokens: list[int]) -> Optional[int]:
        """Return n-gram length if the same n-gram repeats 3+ consecutive times (4+ for n=1)."""
        total = len(gen_tokens)
        if total >= 4 and len(set(gen_tokens[-4:])) == 1:
            return 1
        for n in range(2, 7):
            if total >= n * 3:
                tail = gen_tokens[-n:]
                if gen_tokens[-2 * n : -n] == tail and gen_tokens[-3 * n : -2 * n] == tail:
                    return n
        return None

    def transcribe_pcm16(self, pcm_bytes: bytes) -> tuple[str, float, bool]:
        """Returns (text, pcm_rms_int16, skipped_low_energy)."""
        if len(pcm_bytes) < 2:
            return "", 0.0, True
        # Ensure even byte length for int16
        usable = len(pcm_bytes) - (len(pcm_bytes) % 2)
        audio_i16 = np.frombuffer(pcm_bytes[:usable], dtype="<i2")
        audio_f32 = audio_i16.astype(np.float32)
        pcm_rms = float(np.sqrt(np.mean(audio_f32 * audio_f32)))
        if pcm_rms < self.SILENCE_RMS_THRESHOLD:
            return "", pcm_rms, True
        audio_f32 = audio_f32 / 32768.0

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
                rep_n = self._has_repetition_loop(tokens[2:])
                if rep_n is not None:
                    # Trim the extra consecutive repetitions, keeping the first occurrence
                    drop_count = (3 if rep_n == 1 else 2) * rep_n
                    tokens = tokens[:-drop_count]
                    break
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
        return self._clean_text(raw_text), pcm_rms, False


class RequestToken:
    """Connection-scoped cooperative cancellation token for an STT/assistant request."""

    def __init__(self, req_id: int, conn_closed: threading.Event):
        self.req_id = req_id
        self.conn_closed = conn_closed
        self.cancelled = threading.Event()
        self.future = None

    def is_valid(self) -> bool:
        return not self.cancelled.is_set() and not self.conn_closed.is_set()

    def cancel(self) -> bool:
        self.cancelled.set()
        fut = self.future
        if fut is not None:
            return fut.cancel()
        return False


class DisplayEventBus:
    """
    Non-blocking, bounded TCP JSON-line event broadcaster (port 8766) for VA-3 Display UI.
    Audio/AI threads enqueue events without waiting on slow or disconnected Display sockets.
    """

    VALID_TYPES = {
        "BACKEND_CONNECTED",
        "BACKEND_DISCONNECTED",
        "MIC_STATE",
        "STATE",
        "USER_TRANSCRIPT",
        "ASSISTANT_RESPONSE",
        "REQUEST_CANCELLED",
        "NO_SPEECH",
        "ERROR",
    }

    _instance_lock = threading.Lock()
    _instance_counter = 0

    def __init__(self, host: str = "0.0.0.0", port: int = DEFAULT_EVENT_PORT):
        self.host = host
        self.port = port
        with DisplayEventBus._instance_lock:
            DisplayEventBus._instance_counter += 1
            seq = DisplayEventBus._instance_counter
        self.server_session_id = ((int(time.time()) & 0x00FFFFFF) ^ (seq << 20)) & 0x7FFFFFFF
        if self.server_session_id == 0:
            self.server_session_id = seq
        self._lock = threading.Lock()
        self._rid_lock = threading.Lock()
        self._next_rid = 0
        self._clients: dict[socket.socket, deque[bytes]] = {}
        self._stop = threading.Event()
        self._srv: Optional[socket.socket] = None
        self._accept_thread: Optional[threading.Thread] = None
        self._wake_event = threading.Event()
        self._writer_thread: Optional[threading.Thread] = None

    def next_request_id(self) -> int:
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
        self._accept_thread = threading.Thread(target=self._accept_loop, daemon=True, name="va3_evt_accept")
        self._writer_thread = threading.Thread(target=self._writer_loop, daemon=True, name="va3_evt_write")
        self._accept_thread.start()
        self._writer_thread.start()
        print(f"[EVENT BUS] Listening on {self.host}:{self.port} (VA-3 v{EVENT_PROTOCOL_VERSION})", flush=True)
        return self.port

    def stop(self):
        self._stop.set()
        self._wake_event.set()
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

    def _encode_event(self, event_type: str, rid: int = 0, state: str = "", text: str = "") -> bytes:
        payload = {
            "v": EVENT_PROTOCOL_VERSION,
            "type": event_type,
            "sid": self.server_session_id,
            "rid": int(rid),
        }
        if state:
            payload["state"] = state
        if text:
            # Clean control chars except newline, then bound UTF-8 byte length safely
            clean = text.replace("\r", "")
            raw = json.dumps({**payload, "text": clean}, ensure_ascii=False).encode("utf-8", errors="replace")
            if len(raw) + 1 > MAX_EVENT_LINE_BYTES:
                # Trim text to fit within MAX_EVENT_LINE_BYTES without breaking UTF-8
                budget = max(32, MAX_EVENT_LINE_BYTES - len(json.dumps(payload).encode("utf-8")) - 32)
                trimmed = clean.encode("utf-8", errors="replace")[:budget].decode("utf-8", errors="ignore") + "..."
                payload["text"] = trimmed
                raw = json.dumps(payload, ensure_ascii=False).encode("utf-8", errors="replace")
            return raw + b"\n"
        return (json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8", errors="replace")

    def publish(self, event_type: str, rid: int = 0, state: str = "", text: str = ""):
        if event_type not in self.VALID_TYPES:
            return
        line = self._encode_event(event_type, rid=rid, state=state, text=text)
        with self._lock:
            for q in self._clients.values():
                q.append(line)
        self._wake_event.set()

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
            hello = self._encode_event("BACKEND_CONNECTED", rid=0, state="LISTENING")
            with self._lock:
                q: deque[bytes] = deque(maxlen=32)
                q.append(hello)
                self._clients[conn] = q
            self._wake_event.set()
            print(f"[EVENT BUS] Display client connected: {addr[0]}:{addr[1]}", flush=True)

    def _writer_loop(self):
        while not self._stop.is_set():
            self._wake_event.wait(timeout=0.25)
            self._wake_event.clear()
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
                    print("[EVENT BUS] Display client disconnected", flush=True)


class LocalAssistant:
    """
    In-process CYNEXIS VA-1 Assistant (torch-free).
    - Deterministic commands: IntentEngine -> SafetyValidator -> ActionRegistry (no LLM).
    - Conversational queries: OllamaLLMProvider (llama3.2:3b) with bounded history.
    """

    MAX_HISTORY_TURNS = 5  # 5 user+assistant turns = 10 messages
    LLM_TIMEOUT_S = 30.0

    def __init__(self, use_ollama: bool = True):
        from AI.Intent.engine import intent_engine
        from AI.Actions.actions import register_all_actions, inject_controllers
        from AI.Actions.registry import registry
        from AI.LLM.ollama_provider import OllamaLLMProvider
        from Backend.Robot.rover import MockRoverController
        from Backend.Robot.arm import MockArmController
        from Backend.Robot.gripper import MockGripperController
        from Backend.Robot.Safety.safety import safety
        from core.constants import ActionName
        from core.state import robot_state

        self._intent_engine = intent_engine
        self._registry = registry
        self._safety = safety
        self._ActionName = ActionName
        self._robot_state = robot_state
        self._history: deque[tuple[str, str]] = deque(maxlen=self.MAX_HISTORY_TURNS * 2)

        # Single persistent event loop so Ollama AsyncClient stays bound to one loop
        self._loop = asyncio.new_event_loop()
        self._process_lock = threading.Lock()

        register_all_actions()
        inject_controllers(
            rover=MockRoverController(),
            arm=MockArmController(),
            gripper=MockGripperController(),
        )

        self._llm = OllamaLLMProvider() if use_ollama else None
        self._ollama_ready = False
        if self._llm is not None:
            try:
                self._ollama_ready = self._loop.run_until_complete(self._llm.load())
                if self._ollama_ready:
                    print("[INIT] Pre-warming Ollama model (keep_alive=-1)...", flush=True)
                    self._loop.run_until_complete(
                        asyncio.wait_for(self._llm.generate("Ready."), timeout=180.0)
                    )
            except Exception as exc:
                print(f"[ERROR] Ollama initialization failed: {exc}", flush=True)
                self._ollama_ready = False

    def _build_llm_context(self) -> str:
        lines = [
            "Capabilities: You are CYNEXIS, a voice-controlled robotic assistant running locally on a PC without internet access.",
            "Hardware mode: Rover and arm controllers are in SIMULATED mode (not physically connected).",
            "Strict grounding rules:",
            "- Reply in 1-2 short, concise sentences suitable for TFT display and speech.",
            "- NEVER claim to play music, stream audio, browse the internet, fetch weather/news, or access unavailable device capabilities.",
            "- NEVER claim physical robot movement succeeded or fabricate hardware measurements (battery voltage, temperature, sensor readings).",
            "- If asked to perform an unsupported capability (such as playing music or checking live weather), state clearly that you cannot perform it.",
        ]
        for role, content in self._history:
            lines.append(f"{role}: {content}")
        return "\n".join(lines)

    @staticmethod
    def _handle_datetime_query(text: str) -> Optional[str]:
        """Deterministically answer explicit current date/time queries using timezone-aware PC system time."""
        low = re.sub(r"[?!.,]+$", "", text.lower()).strip()
        asks_time = bool(re.search(
            r"\b(what('?s|\s+is)\s+(the\s+)?(current\s+)?time|what\s+time\s+is\s+it|"
            r"tell\s+me\s+(the\s+)?time|current\s+time|date\s+and\s+time|time\s+and\s+date)\b",
            low,
        ))
        asks_date = bool(re.search(
            r"\b(what('?s|\s+is)\s+(the\s+)?(current\s+|today'?s\s+)?date|today'?s\s+date|"
            r"current\s+date|what\s+day\s+is\s+(it|today))\b",
            low,
        ))
        if not (asks_time or asks_date):
            return None
        now_local = datetime.now().astimezone()
        tz_label = now_local.tzname() or f"UTC{now_local.strftime('%z')}"
        time_str = now_local.strftime("%I:%M %p").lstrip("0")
        date_str = now_local.strftime("%A, %B %d, %Y")
        if asks_time and asks_date:
            return f"It is {time_str} ({tz_label}) on {date_str}."
        if asks_date:
            return f"Today is {date_str} ({tz_label})."
        return f"The current time is {time_str} ({tz_label})."

    @staticmethod
    def _safe_eval_ast(node: ast.AST) -> float:
        _BIN_OPS = {
            ast.Add: operator.add,
            ast.Sub: operator.sub,
            ast.Mult: operator.mul,
            ast.Div: operator.truediv,
            ast.FloorDiv: operator.floordiv,
            ast.Mod: operator.mod,
            ast.Pow: operator.pow,
        }
        _UNARY_OPS = {ast.UAdd: operator.pos, ast.USub: operator.neg}
        if isinstance(node, ast.Expression):
            return LocalAssistant._safe_eval_ast(node.body)
        if isinstance(node, ast.Constant) and isinstance(node.value, (int, float)) and not isinstance(node.value, bool):
            if abs(node.value) > 1e12:
                raise ValueError("Operand out of range")
            return float(node.value)
        if isinstance(node, ast.UnaryOp) and type(node.op) in _UNARY_OPS:
            return _UNARY_OPS[type(node.op)](LocalAssistant._safe_eval_ast(node.operand))
        if isinstance(node, ast.BinOp) and type(node.op) in _BIN_OPS:
            left = LocalAssistant._safe_eval_ast(node.left)
            right = LocalAssistant._safe_eval_ast(node.right)
            if isinstance(node.op, ast.Pow) and (abs(right) > 100 or abs(left) > 1e6):
                raise ValueError("Exponent out of range")
            return _BIN_OPS[type(node.op)](left, right)
        raise ValueError("Unsupported AST node")

    @staticmethod
    def _handle_arithmetic_query(text: str) -> Optional[str]:
        """Safely evaluate simple arithmetic expressions via AST whitelist (no eval)."""
        low = re.sub(r"[?!.,]+$", "", text.lower()).strip()
        m = re.match(r"^(?:what\s+is|what's|calculate|compute|evaluate|solve)?\s*(.+)$", low)
        if not m:
            return None
        expr = m.group(1).strip()
        # Normalize spoken arithmetic words into operators
        word_ops = [
            (r"\bplus\b", "+"),
            (r"\bminus\b", "-"),
            (r"\btimes\b|\bmultiplied\s+by\b", "*"),
            (r"\bdivided\s+by\b|\bover\b", "/"),
        ]
        for pat, sym in word_ops:
            expr = re.sub(pat, sym, expr)
        # Require at least one operator and only safe math characters
        if not re.fullmatch(r"[\d\s.+\-*/()%]+", expr) or not re.search(r"[+\-*/%]", expr):
            return None
        try:
            tree = ast.parse(expr, mode="eval")
            val = LocalAssistant._safe_eval_ast(tree)
            if val.is_integer():
                return f"The answer is {int(val)}."
            return f"The answer is {round(val, 6):g}."
        except ZeroDivisionError:
            return "Cannot divide by zero."
        except Exception:
            return None

    def _format_simulated_action_response(self, action_name: str, res: dict) -> str:
        if action_name == self._ActionName.GET_STATUS.value:
            r = self._robot_state.rover
            return (
                f"Simulated rover status: {r.direction}, speed {r.speed}, "
                f"battery {self._robot_state.battery_pct}% (hardware not connected)."
            )
        if action_name in (
            self._ActionName.FORWARD.value,
            self._ActionName.BACKWARD.value,
            self._ActionName.LEFT.value,
            self._ActionName.RIGHT.value,
        ):
            return f"Simulated {action_name.lower()} command executed (physical rover not connected)."
        if action_name in (self._ActionName.STOP.value, self._ActionName.EMERGENCY_STOP.value):
            return f"{action_name} executed."
        data = res.get("data") or {}
        if isinstance(data, dict) and data.get("speech"):
            return str(data["speech"])
        if res.get("speech"):
            return str(res["speech"])
        return str(res.get("message", f"Action '{action_name}' completed."))

    def process(self, text: str, seq_id: int = 0, cancel_check=None) -> Optional[dict]:
        with self._process_lock:
            return self._process_locked(text, seq_id=seq_id, cancel_check=cancel_check)

    def _process_locked(self, text: str, seq_id: int = 0, cancel_check=None) -> Optional[dict]:
        if cancel_check is not None and not cancel_check():
            print(f"[RECEIVER] Request #{seq_id} cancelled before intent processing", flush=True)
            return None

        action = self._intent_engine.classify(text)
        intent_label = action.value if action is not None else "CONVERSATION"
        print(f"[INTENT #{seq_id}] {intent_label}", flush=True)
        print(f"[ASSISTANT #{seq_id}] Processing request", flush=True)

        # 1. Deterministic Command Path (never uses Ollama)
        if action is not None:
            try:
                if cancel_check is not None and not cancel_check():
                    print(f"[RECEIVER] Request #{seq_id} cancelled before action dispatch ({action.value})", flush=True)
                    return None
                self._safety.validate_action(action.value, {})
                res = self._loop.run_until_complete(self._registry.execute(action.value, {}))
                reply = self._format_simulated_action_response(action.value, res)
                print(f"[RESPONSE #{seq_id}] \"{reply}\"", flush=True)
                return {
                    "intent": action.value,
                    "action": action.value,
                    "response": reply,
                    "llm_s": 0.0,
                }
            except Exception as exc:
                err_msg = f"Command rejected: {exc}"
                print(f"[ERROR #{seq_id}] {err_msg}", flush=True)
                return {
                    "intent": action.value,
                    "action": action.value,
                    "response": err_msg,
                    "llm_s": 0.0,
                }

        # 2. Deterministic System Date/Time & Safe Arithmetic Handlers (no Ollama needed)
        dt_reply = self._handle_datetime_query(text)
        if dt_reply is not None:
            if cancel_check is not None and not cancel_check():
                return None
            self._history.append(("user", text))
            self._history.append(("assistant", dt_reply))
            print(f"[RESPONSE #{seq_id}] \"{dt_reply}\"", flush=True)
            return {"intent": "CONVERSATION", "action": None, "response": dt_reply, "llm_s": 0.0}

        math_reply = self._handle_arithmetic_query(text)
        if math_reply is not None:
            if cancel_check is not None and not cancel_check():
                return None
            self._history.append(("user", text))
            self._history.append(("assistant", math_reply))
            print(f"[RESPONSE #{seq_id}] \"{math_reply}\"", flush=True)
            return {"intent": "CONVERSATION", "action": None, "response": math_reply, "llm_s": 0.0}

        # 3. Conversational Query Path -> Ollama (llama3.2:3b)
        if cancel_check is not None and not cancel_check():
            print(f"[RECEIVER] Request #{seq_id} cancelled before Ollama", flush=True)
            return None

        if self._llm is None:
            reply = "Ollama is disabled."
            print(f"[RESPONSE #{seq_id}] \"{reply}\"", flush=True)
            return {"intent": "CONVERSATION", "action": None, "response": reply, "llm_s": 0.0}

        if not self._ollama_ready:
            try:
                self._ollama_ready = self._loop.run_until_complete(self._llm.load())
            except Exception:
                self._ollama_ready = False

        t_llm = time.time()
        try:
            ctx = self._build_llm_context()
            reply = self._loop.run_until_complete(
                asyncio.wait_for(self._llm.generate(text, context=ctx), timeout=self.LLM_TIMEOUT_S)
            )
            reply = " ".join(reply.split()).strip()
            llm_s = time.time() - t_llm
            print(f"[LLM #{seq_id}] Inference duration: {llm_s:.2f}s", flush=True)
            if not reply or reply.startswith("I'm sorry, I encountered a connection issue"):
                raise RuntimeError("Ollama returned connection error")
            if cancel_check is not None and not cancel_check():
                print(f"[RECEIVER] Request #{seq_id} cancelled after Ollama (history/reply discarded)", flush=True)
                return None
            self._history.append(("user", text))
            self._history.append(("assistant", reply))
            print(f"[RESPONSE #{seq_id}] \"{reply}\"", flush=True)
            return {"intent": "CONVERSATION", "action": None, "response": reply, "llm_s": round(llm_s, 3)}
        except asyncio.TimeoutError:
            llm_s = time.time() - t_llm
            print(f"[ERROR #{seq_id}] Ollama inference timed out after {llm_s:.2f}s", flush=True)
            return {
                "intent": "CONVERSATION",
                "action": None,
                "response": "I timed out waiting for the local AI model.",
                "llm_s": round(llm_s, 3),
            }
        except Exception as exc:
            llm_s = time.time() - t_llm
            self._ollama_ready = False
            print(f"[ERROR #{seq_id}] Ollama inference error: {exc}", flush=True)
            return {
                "intent": "CONVERSATION",
                "action": None,
                "response": "Local AI service is currently unavailable.",
                "llm_s": round(llm_s, 3),
            }


def forward_to_assistant(
    text: str,
    assistant_url: Optional[str],
    play_local: bool = True,
    local_assistant: Optional[LocalAssistant] = None,
    seq_id: int = 0,
    cancel_check=None,
) -> Optional[dict]:
    """Send recognized speech text to CYNEXIS /api/conversation/text, or run LocalAssistant."""
    if cancel_check is not None and not cancel_check():
        return None
    if assistant_url:
        payload = json.dumps({"text": text, "play_local": play_local}).encode("utf-8")
        req = urllib.request.Request(
            assistant_url,
            data=payload,
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        try:
            with urllib.request.urlopen(req, timeout=15) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except (urllib.error.URLError, TimeoutError, json.JSONDecodeError, OSError) as exc:
            if local_assistant is None:
                print(f"[ERROR #{seq_id}] Assistant HTTP call failed: {exc}", flush=True)
                return None
    if local_assistant is not None:
        return local_assistant.process(text, seq_id=seq_id, cancel_check=cancel_check)
    return None


def handle_client(
    conn: socket.socket,
    addr,
    stt: OnnxWhisperTinyEn,
    executor: ThreadPoolExecutor,
    assistant_url: Optional[str] = None,
    play_local: bool = True,
    local_assistant: Optional[LocalAssistant] = None,
    event_bus: Optional[DisplayEventBus] = None,
):
    print(f"[RECEIVER] Client connected: {addr[0]}:{addr[1]}", flush=True)
    rx_buf = bytearray()
    utt_pcm = bytearray()
    utt_capped = False
    send_lock = threading.Lock()
    req_lock = threading.Lock()
    conn_closed = threading.Event()
    pending_tokens: deque[RequestToken] = deque()
    utt_seq = 0

    def _emit(event_type: str, rid: int = 0, state: str = "", text: str = ""):
        if event_bus is not None:
            event_bus.publish(event_type, rid=rid, state=state, text=text)

    def _cancel_all_requests(reason: str):
        with req_lock:
            tokens = list(pending_tokens)
        if not tokens:
            return
        queued_cancelled = 0
        for tok in tokens:
            if tok.cancel():
                queued_cancelled += 1
            _emit("REQUEST_CANCELLED", rid=tok.req_id)
        print(
            f"[RECEIVER] Invalidated {len(tokens)} request(s) ({queued_cancelled} queued cancelled) [{reason}]",
            flush=True,
        )

    def _transcribe_and_reply(token: RequestToken, pcm_data: bytes):
        seq_id = token.req_id
        try:
            if not token.is_valid():
                print(f"[RECEIVER] Request #{seq_id} cancelled before Whisper", flush=True)
                _emit("REQUEST_CANCELLED", rid=seq_id)
                return

            _emit("STATE", rid=seq_id, state="TRANSCRIBING")
            dur_s = len(pcm_data) / (SAMPLE_RATE * 2)
            frames = len(pcm_data) // FRAME_BYTES
            t0 = time.time()
            try:
                text, pcm_rms, skipped = stt.transcribe_pcm16(pcm_data)
            except Exception as exc:
                print(f"[STT #{seq_id}] ERROR: {exc}", flush=True)
                _emit("ERROR", rid=seq_id, text=f"STT error: {exc}")
                text, pcm_rms, skipped = "", 0.0, False
            dt = time.time() - t0

            if not token.is_valid():
                print(f"[RECEIVER] Request #{seq_id} cancelled after Whisper (result discarded)", flush=True)
                _emit("REQUEST_CANCELLED", rid=seq_id)
                return

            if skipped:
                print(
                    f"[STT #{seq_id}] SKIPPED low-energy ({dur_s:.2f}s, {frames} frames, rms={pcm_rms:.1f} < {stt.SILENCE_RMS_THRESHOLD:.1f})",
                    flush=True,
                )
                _emit("NO_SPEECH", rid=seq_id)
                reply_text = ""
            else:
                clean_text, is_non_speech = normalize_and_filter_transcript(text)
                if is_non_speech:
                    print(
                        f"[STT #{seq_id}] FILTERED non-speech ({dur_s:.2f}s, {frames} frames, rms={pcm_rms:.1f}, {dt:.2f}s infer): \"{text}\"",
                        flush=True,
                    )
                    _emit("NO_SPEECH", rid=seq_id)
                    reply_text = ""
                else:
                    print(
                        f"[STT #{seq_id}] ({dur_s:.2f}s, {frames} frames, rms={pcm_rms:.1f}, {dt:.2f}s infer) -> \"{clean_text}\"",
                        flush=True,
                    )
                    # Publish user transcript & THINKING immediately before Ollama/action processing
                    _emit("USER_TRANSCRIPT", rid=seq_id, text=clean_text)
                    reply_text = clean_text
                    if assistant_url or local_assistant is not None:
                        _emit("STATE", rid=seq_id, state="THINKING")
                        res = forward_to_assistant(
                            clean_text,
                            assistant_url,
                            play_local=play_local,
                            local_assistant=local_assistant,
                            seq_id=seq_id,
                            cancel_check=token.is_valid,
                        )
                        if res is None or not token.is_valid():
                            if not token.is_valid():
                                print(f"[RECEIVER] Request #{seq_id} cancelled before transmit (reply discarded)", flush=True)
                                _emit("REQUEST_CANCELLED", rid=seq_id)
                                return
                            _emit("ERROR", rid=seq_id, text="Assistant did not return a response.")
                        else:
                            ai_resp = str(res.get("response", "")).strip()
                            if ai_resp:
                                _emit("ASSISTANT_RESPONSE", rid=seq_id, text=ai_resp)
                                single_line = ai_resp.replace("\n", " ").strip()
                                reply_text = f"{clean_text} -> {single_line}"[:240]

            if not token.is_valid():
                print(f"[RECEIVER] Request #{seq_id} cancelled before transmit (reply discarded)", flush=True)
                return

            reply = (reply_text + "\n").encode("utf-8", errors="replace")
            with send_lock:
                if token.is_valid():
                    try:
                        conn.sendall(reply)
                    except OSError:
                        pass
        finally:
            with req_lock:
                try:
                    pending_tokens.remove(token)
                except ValueError:
                    pass

    try:
        while True:
            chunk = conn.recv(4096)
            if not chunk:
                # Client closed connection before PKT_END; discard incomplete audio & cancel pending requests
                conn_closed.set()
                if len(utt_pcm) > 0:
                    print(
                        f"[RECEIVER] Client closed mid-utterance ({len(utt_pcm)} bytes discarded)",
                        flush=True,
                    )
                    utt_pcm.clear()
                _cancel_all_requests("client EOF")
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
                    remaining = MAX_UTT_BYTES - len(utt_pcm)
                    if remaining > 0:
                        utt_pcm.extend(payload[:remaining])
                    if len(payload) > remaining and not utt_capped:
                        utt_capped = True
                        print(f"[RECEIVER] Utterance buffer capped at {MAX_UTT_BYTES} bytes", flush=True)
                elif pkt_type == PKT_CANCEL:
                    if len(utt_pcm) > 0:
                        print(
                            f"[RECEIVER] Utterance cancelled by client ({len(utt_pcm)} bytes discarded)",
                            flush=True,
                        )
                        utt_pcm.clear()
                    else:
                        print("[RECEIVER] Cancel received (no buffered audio)", flush=True)
                    utt_capped = False
                    _cancel_all_requests("client PKT_CANCEL")
                elif pkt_type == PKT_END:
                    utt_capped = False
                    if len(utt_pcm) > 0:
                        pcm_copy = bytes(utt_pcm)
                        utt_pcm.clear()
                        with req_lock:
                            if len(pending_tokens) >= MAX_PENDING_REQUESTS:
                                print(
                                    f"[RECEIVER] Request queue full ({MAX_PENDING_REQUESTS}), dropping utterance",
                                    flush=True,
                                )
                                continue
                            if event_bus is not None:
                                req_id = event_bus.next_request_id()
                            else:
                                utt_seq += 1
                                req_id = utt_seq
                            token = RequestToken(req_id, conn_closed)
                            pending_tokens.append(token)
                            fut = executor.submit(_transcribe_and_reply, token, pcm_copy)
                            token.future = fut
                    else:
                        with send_lock:
                            try:
                                conn.sendall(b"\n")
                            except OSError:
                                pass
                else:
                    print(f"[RECEIVER] Unknown packet type: 0x{pkt_type:02x}", flush=True)
    except (ConnectionResetError, OSError) as exc:
        conn_closed.set()
        print(f"[RECEIVER] Connection error ({addr[0]}:{addr[1]}): {exc}", flush=True)
    finally:
        conn_closed.set()
        _cancel_all_requests("connection closed")
        try:
            conn.close()
        except OSError:
            pass
        print(f"[RECEIVER] Client disconnected: {addr[0]}:{addr[1]}", flush=True)


def run_server(
    host: str,
    port: int,
    model_dir: Path,
    threads: int,
    assistant_url: Optional[str] = None,
    play_local: bool = True,
    use_local_assistant: bool = False,
    event_port: int = DEFAULT_EVENT_PORT,
):
    print(f"[INIT] Loading ONNX Whisper tiny.en from {model_dir} ...", flush=True)
    stt = OnnxWhisperTinyEn(model_dir=model_dir, threads=threads)
    print(f"[INIT] Model loaded in {stt.load_s:.2f}s", flush=True)
    local_assistant = None
    if use_local_assistant:
        local_assistant = LocalAssistant()
        print("[INIT] In-process LocalAssistant (IntentEngine + Safety + Actions) ready", flush=True)
    if assistant_url:
        print(f"[INIT] Assistant HTTP URL -> {assistant_url} (play_local={play_local})", flush=True)

    event_bus = DisplayEventBus(host=host, port=event_port)
    event_bus.start()

    executor = ThreadPoolExecutor(max_workers=1, thread_name_prefix="onnx_stt")
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((host, port))
    srv.listen(4)
    print(f"[RECEIVER] Listening on {host}:{port} (16 kHz mono int16 PCM)", flush=True)

    try:
        while True:
            conn, addr = srv.accept()
            t = threading.Thread(
                target=handle_client,
                args=(conn, addr, stt, executor, assistant_url, play_local, local_assistant, event_bus),
                daemon=True,
            )
            t.start()
    except KeyboardInterrupt:
        print("\n[RECEIVER] Shutting down.", flush=True)
    finally:
        event_bus.stop()
        srv.close()
        executor.shutdown(wait=False)


def main():
    parser = argparse.ArgumentParser(description="CYNEXIS ONNX Whisper TCP STT Receiver")
    parser.add_argument("--host", default="0.0.0.0", help="Bind host (default: 0.0.0.0)")
    parser.add_argument("--port", type=int, default=8765, help="Bind port (default: 8765)")
    parser.add_argument("--event-port", type=int, default=DEFAULT_EVENT_PORT, help="Display UI event port (default: 8766)")
    parser.add_argument("--model-dir", type=Path, default=DEFAULT_MODEL_DIR, help="ONNX model directory")
    parser.add_argument("--threads", type=int, default=4, help="ONNX Runtime intra-op threads")
    parser.add_argument("--assistant", action="store_true", help="Enable in-process LocalAssistant (IntentEngine + Safety + Actions)")
    parser.add_argument("--assistant-url", default=None, help="Forward speech to CYNEXIS HTTP /api/conversation/text URL")
    parser.add_argument("--no-tts", action="store_true", help="Disable local PC speaker TTS playback")
    args = parser.parse_args()
    assistant_url = args.assistant_url
    run_server(
        args.host,
        args.port,
        args.model_dir,
        args.threads,
        assistant_url=assistant_url,
        play_local=not args.no_tts,
        use_local_assistant=bool(args.assistant or args.assistant_url),
        event_port=args.event_port,
    )


if __name__ == "__main__":
    main()

