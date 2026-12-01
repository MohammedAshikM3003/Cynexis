"""
CYNEXIS VA-3.5.12 M5 — Host Fault-Injection Matrix (Python Simulation)
Compares Baseline A (50 frames, 1500ms no-progress) vs Candidate C (75 frames, 1800ms no-progress).
Models non-zero initial ring occupancy, limited catch-up throughput, partial sends,
connection loss during audio/END, MIC OFF cancellation, ring wraparound, and millis() wraparound.
"""

from dataclasses import dataclass

FRAME_MS = 20
FRAME_BYTES = 640
HDR_BYTES = 5
BATCH_FRAMES = 8  # Matches STT_TX_BATCH_FRAMES=8 in stt_tx_sm.h
SND_BUF_CAP = 5760
PKT_DEADLINE_MS = 5000
LOOP_TICK_MS = 5


@dataclass
class FaultResult:
    cfg: str
    scenario: str
    gen_pcm_b: int
    queued_pcm_b: int
    accepted_b: int
    rx_confirmed_b: int
    max_ring: int
    max_pend_age_ms: int
    discarded_b: int
    recovery_ms: int
    status: str


def run_case(cfg: str, ring_cap: int, no_prog_ms: int, scenario: str, utt_ms: int,
             stalls: list[tuple[int, int]], init_ring: int = 0, partial: bool = False,
             catchup_bps_factor: float = 4.0, close_at_ms: int = -1, close_on_end: bool = False,
             cancel_at_ms: int = -1, cancel_during_proc: bool = False,
             millis_offset: int = 0) -> FaultResult:
    ring = init_ring
    head = init_ring % ring_cap
    tail = 0
    max_ring = ring
    snd_buf = 0
    pending_len = 0
    pending_sent = 0
    pending_is_end = False
    pending_frames = 0
    last_prog_t = millis_offset
    pkt_start_t = millis_offset
    max_pend_age = 0

    gen_frames = 0
    queued_frames = init_ring
    accepted_b = 0
    rx_confirmed_b = 0
    utt_ended = False
    max_rec_ms = 0

    for dt in range(0, utt_ms + 5000, LOOP_TICK_MS):
        t = (millis_offset + dt) & 0xFFFFFFFF
        in_stall = any(s0 <= dt < s1 for s0, s1 in stalls)

        if not in_stall and snd_buf > 0:
            drain = int(160 * catchup_bps_factor)  # 32KB/s = 160B per 5ms * factor
            snd_buf = max(0, snd_buf - drain)

        if cancel_at_ms >= 0 and dt >= cancel_at_ms:
            return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                             accepted_b, rx_confirmed_b, max_ring, max_pend_age,
                             (ring + pending_frames) * FRAME_BYTES, 0, "CANCEL_MIC_OFF")

        if close_at_ms >= 0 and dt >= close_at_ms:
            return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                             accepted_b, rx_confirmed_b, max_ring, max_pend_age,
                             (ring + pending_frames) * FRAME_BYTES, 0, "CONN_LOST_AUDIO")

        if dt < utt_ms and (dt % FRAME_MS) == 0:
            gen_frames += 1
            if ring >= ring_cap:
                return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                                 accepted_b, rx_confirmed_b, max_ring, max_pend_age,
                                 (ring + pending_frames) * FRAME_BYTES, 0, "FAIL_RING_OVERFLOW")
            head = (head + 1) % ring_cap
            ring += 1
            queued_frames += 1
            if ring > max_ring:
                max_ring = ring
        elif dt >= utt_ms and not utt_ended:
            utt_ended = True

        if pending_len > 0:
            age = (t - pkt_start_t) & 0xFFFFFFFF
            noprog = (t - last_prog_t) & 0xFFFFFFFF
            if age > max_pend_age:
                max_pend_age = age
            if noprog >= no_prog_ms or age >= PKT_DEADLINE_MS:
                return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                                 accepted_b, rx_confirmed_b, max_ring, max_pend_age,
                                 (ring + pending_frames) * FRAME_BYTES, 0, "FAIL_TX_STALL_TIMEOUT")

            if pending_is_end and close_on_end:
                return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                                 accepted_b, rx_confirmed_b, max_ring, max_pend_age, 0, 0, "CONN_LOST_END")

            rem = pending_len - pending_sent
            if in_stall:
                n = -1
            else:
                avail = max(0, SND_BUF_CAP - snd_buf)
                if partial and avail > 600:
                    avail = min(avail, 645)
                n = -1 if avail == 0 else min(rem, avail)

            if n > 0:
                snd_buf += n
                pending_sent += n
                accepted_b += n
                if noprog >= 50 and noprog > max_rec_ms:
                    max_rec_ms = noprog
                last_prog_t = t

            if pending_sent >= pending_len:
                if pending_is_end:
                    if cancel_during_proc:
                        return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                                         accepted_b, rx_confirmed_b, max_ring, max_pend_age, 0, max_rec_ms, "CANCEL_DURING_PROC")
                    rx_confirmed_b = queued_frames * FRAME_BYTES
                    return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                                     accepted_b, rx_confirmed_b, max_ring, max_pend_age, 0, max_rec_ms, "PASS_END_ACK")
                pending_len = 0
                pending_sent = 0
                pending_frames = 0
        else:
            if ring > 0:
                b = min(ring, BATCH_FRAMES)
                tail = (tail + b) % ring_cap
                ring -= b
                pending_frames = b
                pending_len = HDR_BYTES + b * FRAME_BYTES
                pending_sent = 0
                pending_is_end = False
                last_prog_t = t
                pkt_start_t = t
            elif utt_ended:
                pending_frames = 0
                pending_len = HDR_BYTES
                pending_sent = 0
                pending_is_end = True
                last_prog_t = t
                pkt_start_t = t

    return FaultResult(cfg, scenario, gen_frames * FRAME_BYTES, queued_frames * FRAME_BYTES,
                     accepted_b, rx_confirmed_b, max_ring, max_pend_age, 0, max_rec_ms, "TIMEOUT")


def main():
    scenarios = [
        ("01_normal", 2000, [], {}),
        ("02_stall_200ms", 2000, [(400, 600)], {}),
        ("03_stall_500ms", 2000, [(400, 900)], {}),
        ("04_stall_1000ms", 2500, [(400, 1400)], {}),
        ("05_stall_1093ms", 2500, [(400, 1493)], {}),
        ("06_stall_1328ms", 2500, [(400, 1728)], {}),
        ("07_stall_1503ms", 3000, [(400, 1903)], {}),
        ("08_stall_1800ms", 3000, [(400, 2200)], {}),
        ("09_stall_2000ms", 3000, [(400, 2400)], {}),
        ("10_stall_3000ms", 4000, [(400, 3400)], {}),
        ("11_intermittent", 4000, [(300, 700), (1300, 1900), (2600, 3100)], {}),
        ("12_init_occ_20_1093ms", 2500, [(400, 1493)], {"init_ring": 20}),
        ("13_partial_sends", 2000, [], {"partial": True}),
        ("14_slow_catchup_1.5x", 2500, [(400, 1200)], {"catchup_bps_factor": 1.5}),
        ("15_conn_loss_audio", 2000, [], {"close_at_ms": 800}),
        ("16_conn_loss_end", 2000, [], {"close_on_end": True}),
        ("17_cancel_during_stall", 2000, [(400, 1400)], {"cancel_at_ms": 900}),
        ("18_cancel_during_proc", 2000, [], {"cancel_during_proc": True}),
        ("19_ring_wraparound", 6000, [(500, 1400), (2500, 3400)], {}),
        ("20_millis_wraparound", 2500, [(400, 1300)], {"millis_offset": 0xFFFFFC00}),
    ]
    print(f"{'Cfg':6s} {'Scenario':22s} {'GenPCM':>7s} {'AccB':>7s} {'RxB':>7s} {'MaxR':>4s} {'MaxAge':>6s} {'DiscB':>6s} {'RecMs':>5s} {'Status'}")
    for name, ums, stalls, kw in scenarios:
        for cfg, rcap, npt in [("BaseA", 50, 1500), ("CandC", 75, 1800)]:
            r = run_case(cfg, rcap, npt, name, ums, stalls, **kw)
            print(f"{r.cfg:6s} {r.scenario:22s} {r.gen_pcm_b:7d} {r.accepted_b:7d} {r.rx_confirmed_b:7d} {r.max_ring:4d} {r.max_pend_age_ms:6d} {r.discarded_b:6d} {r.recovery_ms:5d} {r.status}")


if __name__ == "__main__":
    main()

