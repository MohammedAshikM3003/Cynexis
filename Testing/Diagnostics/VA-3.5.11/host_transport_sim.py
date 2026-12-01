"""
CYNEXIS VA-3.5.11 — Host-Side Audio Transport Fault Simulation (Python)
Models exact SttTxSm + 50-frame capture ring + 5,760B lwIP TCP_SND_BUF semantics
under normal, EAGAIN, partial-send, stall, disconnect, and cancel scenarios.
"""

from dataclasses import dataclass

FRAME_MS = 20
FRAME_BYTES = 640
HDR_BYTES = 5
BATCH_FRAMES = 6
RING_CAP = 50
SND_BUF_CAP = 5760
NO_PROG_TIMEOUT_MS = 1500
PKT_DEADLINE_MS = 3000
LOOP_TICK_MS = 5  # ~5ms main-loop cadence during active speech


@dataclass
class SimResult:
    name: str
    ring_cap: int
    audio_gen_b: int
    max_ring: int
    max_pending_b: int
    accepted_pcm_b: int
    rx_confirmed_b: int
    discarded_b: int
    recovery_ms: int
    status: str


def run_scenario(name: str, utt_ms: int, stalls: list[tuple[int, int]], partial_mode: bool = False,
                 close_at_ms: int = -1, cancel_at_ms: int = -1, ring_cap: int = RING_CAP,
                 snd_buf_cap: int = SND_BUF_CAP) -> SimResult:
    ring = 0
    max_ring = 0
    snd_buf = 0
    pending_len = 0
    pending_sent = 0
    pending_is_end = False
    pending_frames = 0
    last_prog_ms = 0
    pkt_start_ms = 0
    max_pending_b = 0

    gen_frames = 0
    accepted_pcm_b = 0
    rx_confirmed_b = 0
    discarded_b = 0
    utt_ended = False
    max_stall_rec_ms = 0

    # Simulate up to utt_ms + 4000ms drain
    for t in range(0, utt_ms + 4000, LOOP_TICK_MS):
        in_stall = any(s0 <= t < s1 for s0, s1 in stalls)

        # Receiver drains TCP_SND_BUF when not stalled
        if not in_stall and snd_buf > 0:
            drain = min(snd_buf, 1436 * 2)  # ~2 MSS per 5ms
            snd_buf -= drain

        if cancel_at_ms >= 0 and t >= cancel_at_ms:
            discarded_b = (ring + pending_frames) * FRAME_BYTES
            return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                             accepted_pcm_b, rx_confirmed_b, discarded_b, 0, "CANCELLED_MIC_OFF")

        if close_at_ms >= 0 and t >= close_at_ms:
            discarded_b = (ring + pending_frames) * FRAME_BYTES
            return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                             accepted_pcm_b, rx_confirmed_b, discarded_b, 0, "TCP_CLOSED")

        # Generate 1 frame every 20ms while speaking
        if t < utt_ms and (t % FRAME_MS) == 0:
            gen_frames += 1
            if ring >= ring_cap:
                discarded_b = (ring + pending_frames) * FRAME_BYTES
                return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                                 accepted_pcm_b, rx_confirmed_b, discarded_b, 0, "FAIL_RING_OVERFLOW")
            ring += 1
            if ring > max_ring:
                max_ring = ring
        elif t >= utt_ms and not utt_ended:
            utt_ended = True

        # Step TX state machine (1 send per loop)
        if pending_len > 0:
            if (t - last_prog_ms) >= NO_PROG_TIMEOUT_MS or (t - pkt_start_ms) >= PKT_DEADLINE_MS:
                discarded_b = (ring + pending_frames) * FRAME_BYTES
                return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                                 accepted_pcm_b, rx_confirmed_b, discarded_b, 0, "FAIL_TX_STALL_TIMEOUT")

            rem = pending_len - pending_sent
            if rem > max_pending_b:
                max_pending_b = rem
            if in_stall:
                n = -1  # EAGAIN
            else:
                avail_snd = max(0, snd_buf_cap - snd_buf)
                if partial_mode and avail_snd > 600:
                    avail_snd = min(avail_snd, 645)
                if avail_snd == 0:
                    n = -1  # EAGAIN
                else:
                    n = min(rem, avail_snd)
                    snd_buf += n
                    pending_sent += n
                    if (t - last_prog_ms) > max_stall_rec_ms and (t - last_prog_ms) >= 50:
                        max_stall_rec_ms = t - last_prog_ms
                    last_prog_ms = t

            if pending_sent >= pending_len:
                if pending_is_end:
                    rx_confirmed_b = accepted_pcm_b  # END delivered & ACKed
                    return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                                     accepted_pcm_b, rx_confirmed_b, 0, max_stall_rec_ms, "PASS_END_ACK")
                else:
                    accepted_pcm_b += pending_frames * FRAME_BYTES
                    rx_confirmed_b = accepted_pcm_b
                pending_len = 0
                pending_sent = 0
                pending_frames = 0
        else:
            if ring > 0:
                b = min(ring, BATCH_FRAMES)
                ring -= b
                pending_frames = b
                pending_len = HDR_BYTES + b * FRAME_BYTES
                pending_sent = 0
                pending_is_end = False
                last_prog_ms = t
                pkt_start_ms = t
            elif utt_ended:
                pending_frames = 0
                pending_len = HDR_BYTES
                pending_sent = 0
                pending_is_end = True
                last_prog_ms = t
                pkt_start_ms = t

    return SimResult(name, ring_cap, gen_frames * FRAME_BYTES, max_ring, max_pending_b,
                     accepted_pcm_b, rx_confirmed_b, 0, max_stall_rec_ms, "TIMEOUT")


def main():
    cases = [
        ("1_normal", 2000, [], False, -1, -1, 50, 5760),
        ("2_repeated_eagain_short", 2000, [(400, 500), (900, 1000)], False, -1, -1, 50, 5760),
        ("3_partial_sends", 2000, [], True, -1, -1, 50, 5760),
        ("4_stall_200ms", 2000, [(500, 700)], False, -1, -1, 50, 5760),
        ("5_stall_500ms", 2000, [(500, 1000)], False, -1, -1, 50, 5760),
        ("6_stall_1000ms", 2500, [(500, 1500)], False, -1, -1, 50, 5760),
        ("7_stall_1328ms", 2500, [(500, 1828)], False, -1, -1, 50, 5760),
        ("8_stall_1503ms", 2500, [(500, 2003)], False, -1, -1, 50, 5760),
        ("9_stall_2000ms", 3000, [(500, 2500)], False, -1, -1, 50, 5760),
        ("10_stall_3000ms", 4000, [(500, 3500)], False, -1, -1, 50, 5760),
        ("11_intermittent_stalls", 4000, [(300, 600), (1200, 1600), (2200, 2550)], False, -1, -1, 50, 5760),
        ("12_conn_closure", 2000, [], False, 800, -1, 50, 5760),
        ("13_cancel_during_stall", 2000, [(500, 1400)], False, -1, 900, 50, 5760),
        ("14_recovery_after_partial", 2000, [(500, 1100)], True, -1, -1, 50, 5760),
        # Candidate B+E envelope test (100 frames = 2,000 ms ring, 11,520 B staging)
        ("15_candidate_100f_1328ms", 2500, [(500, 1828)], False, -1, -1, 100, 5760),
        ("16_candidate_100f_1503ms", 2500, [(500, 2003)], False, -1, -1, 100, 5760),
    ]
    print(f"{'Scenario':26s} {'Ring':>4s} {'GenB':>7s} {'MaxR':>4s} {'MaxPnd':>6s} {'AccB':>7s} {'RxB':>7s} {'DiscB':>6s} {'RecMs':>5s} {'Status'}")
    for c in cases:
        r = run_scenario(*c)
        print(f"{r.name:26s} {r.ring_cap:4d} {r.audio_gen_b:7d} {r.max_ring:4d} {r.max_pending_b:6d} {r.accepted_pcm_b:7d} {r.rx_confirmed_b:7d} {r.discarded_b:6d} {r.recovery_ms:5d} {r.status}")


if __name__ == "__main__":
    main()

