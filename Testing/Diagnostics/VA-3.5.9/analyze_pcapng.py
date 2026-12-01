import struct
import socket
from collections import defaultdict

PCAP = r"D:\Cynexis\Testing\Diagnostics\VA-3.5.9\va359_pktmon.pcapng"
ESP_IP = "192.168.137.157"
PC_IP = "192.168.137.1"


def seq_lt(a: int, b: int) -> bool:
    return ((a - b) & 0xFFFFFFFF) > 0x80000000


def seq_le(a: int, b: int) -> bool:
    return a == b or seq_lt(a, b)


def parse_ws_option(tcp_opts: bytes):
    i = 0
    while i < len(tcp_opts):
        kind = tcp_opts[i]
        if kind == 0:
            break
        if kind == 1:
            i += 1
            continue
        if i + 1 >= len(tcp_opts):
            break
        olen = tcp_opts[i + 1]
        if olen < 2 or i + olen > len(tcp_opts):
            break
        if kind == 3 and olen == 3:
            return tcp_opts[i + 2]
        i += olen
    return None


def parse_pcapng(path: str):
    ifaces = []
    with open(path, "rb") as f:
        data = f.read()
    pos = 0
    n = len(data)
    raw_count = 0
    tcp_pkts = []
    while pos + 12 <= n:
        btype, blen = struct.unpack_from("<II", data, pos)
        if blen < 12 or pos + blen > n:
            break
        body = data[pos + 8 : pos + blen - 4]
        if btype == 0x00000001:  # IDB
            link_type = struct.unpack_from("<H", body, 0)[0]
            ts_unit = 1e-6
            opos = 8
            while opos + 4 <= len(body):
                oc, ol = struct.unpack_from("<HH", body, opos)
                opos += 4
                if oc == 0:
                    break
                val = body[opos : opos + ol]
                if oc == 9 and ol >= 1:
                    b = val[0]
                    ts_unit = (2.0 ** -(b & 0x7F)) if (b & 0x80) else (10.0 ** -b)
                opos += (ol + 3) & ~3
            ifaces.append((link_type, ts_unit))
        elif btype == 0x00000006:  # EPB
            raw_count += 1
            if_id, ts_hi, ts_lo, cap_len, orig_len = struct.unpack_from("<IIIII", body, 0)
            ts_unit = ifaces[if_id][1] if if_id < len(ifaces) else 1e-6
            ts = ((ts_hi << 32) | ts_lo) * ts_unit
            pkt = body[20 : 20 + cap_len]
            if len(pkt) >= 14:
                eth_type = struct.unpack_from("!H", pkt, 12)[0]
                if eth_type == 0x0800 and len(pkt) >= 34:
                    ip = pkt[14:]
                    ihl = (ip[0] & 0x0F) * 4
                    proto = ip[9]
                    tot_len = struct.unpack_from("!H", ip, 2)[0]
                    ip_id = struct.unpack_from("!H", ip, 4)[0]
                    src_ip = socket.inet_ntoa(ip[12:16])
                    dst_ip = socket.inet_ntoa(ip[16:20])
                    if proto == 6 and len(ip) >= ihl + 20:
                        tcp = ip[ihl:]
                        sport, dport, seq, ack, off_flags, win = struct.unpack_from("!HHIIHH", tcp, 0)
                        doff = ((off_flags >> 12) & 0xF) * 4
                        flags = off_flags & 0x3F
                        tcp_len = max(0, tot_len - ihl - doff)
                        ws = parse_ws_option(tcp[20:doff]) if (flags & 0x02 and doff > 20) else None
                        if {src_ip, dst_ip} == {ESP_IP, PC_IP} and ({sport, dport} & {8765, 8766}):
                            tcp_pkts.append(
                                (ts, if_id, src_ip, dst_ip, sport, dport, seq, ack, flags, win, tcp_len, ip_id, ws)
                            )
        pos += blen
    return raw_count, ifaces, tcp_pkts


def main():
    raw_count, ifaces, pkts = parse_pcapng(PCAP)
    print(f"Raw EPBs={raw_count}, Interfaces={ifaces}, Matching TCP records={len(pkts)}")

    dedup = []
    last_seen = {}
    for p in pkts:
        ts, if_id, src, dst, sp, dp, seq, ack, flags, win, tlen, ip_id, ws = p
        key = (src, dst, sp, dp, seq, ack, flags, tlen, ip_id)
        prev_ts = last_seen.get(key)
        if prev_ts is not None and (ts - prev_ts) < 0.05:
            continue
        last_seen[key] = ts
        dedup.append(p)

    print(f"Deduplicated TCP packets={len(dedup)}")
    conns = defaultdict(list)
    for p in dedup:
        _, _, src, dst, sp, dp, *_ = p
        conn_key = (sp, dp) if src == ESP_IP else (dp, sp)  # (esp_port, srv_port)
        conns[conn_key].append(p)

    for (esp_port, srv_port), cp in sorted(conns.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        if len(cp) < 2:
            continue
        t0, t1 = cp[0][0], cp[-1][0]
        esp_tx = [x for x in cp if x[2] == ESP_IP]
        pc_tx = [x for x in cp if x[2] == PC_IP]

        syn_t = [x[0] for x in esp_tx if (x[8] & 0x02)]
        synack_t = [x[0] for x in pc_tx if (x[8] & 0x12) == 0x12]
        ack3_t = [x[0] for x in esp_tx if synack_t and x[0] >= synack_t[0] and (x[8] & 0x10) and not (x[8] & 0x02)]
        syn_to_synack_ms = ((synack_t[0] - syn_t[0]) * 1000.0) if (syn_t and synack_t) else -1.0
        handshake_rtt_ms = ((ack3_t[0] - syn_t[0]) * 1000.0) if (syn_t and ack3_t) else -1.0

        esp_ws = next((x[12] for x in esp_tx if x[12] is not None), None)
        pc_ws = next((x[12] for x in pc_tx if x[12] is not None), None)
        pc_scale = (1 << pc_ws) if pc_ws is not None else 1

        fins = sum(1 for x in cp if (x[8] & 0x01))
        rsts = sum(1 for x in cp if (x[8] & 0x04))

        pc_non_rst_wins = [x[9] * pc_scale for x in pc_tx if not (x[8] & 0x04)]
        min_pc_win = min(pc_non_rst_wins) if pc_non_rst_wins else -1
        zero_win = sum(1 for w in pc_non_rst_wins if w == 0)

        max_seq = None
        retrans = 0
        ooo = 0
        max_esp_gap_ms = 0.0
        prev_esp_ts = None
        for x in esp_tx:
            ts, _, _, _, _, _, seq, ack, flags, win, tlen, _, _ = x
            if prev_esp_ts is not None:
                max_esp_gap_ms = max(max_esp_gap_ms, (ts - prev_esp_ts) * 1000.0)
            prev_esp_ts = ts
            if tlen > 0:
                end_seq = (seq + tlen) & 0xFFFFFFFF
                if max_seq is not None and seq_lt(seq, max_seq):
                    if seq_le(end_seq, max_seq):
                        retrans += 1
                    else:
                        ooo += 1
                if max_seq is None or seq_lt(max_seq, end_seq):
                    max_seq = end_seq

        dup_acks = 0
        last_ack = None
        last_win = None
        for x in pc_tx:
            tlen, flags, ack, win = x[10], x[8], x[7], x[9]
            if tlen == 0 and (flags & 0x17) == 0x10:
                if last_ack == ack and last_win == win:
                    dup_acks += 1
                last_ack, last_win = ack, win

        unacked = {}
        ack_delays = []
        for x in cp:
            ts, _, src, _, _, _, seq, ack, flags, _, tlen, _, _ = x
            if src == ESP_IP and tlen > 0:
                unacked[(seq + tlen) & 0xFFFFFFFF] = ts
            elif src == PC_IP and (flags & 0x10):
                done = [s for s in unacked if seq_le(s, ack)]
                for s in done:
                    ack_delays.append((ts - unacked.pop(s)) * 1000.0)
        mean_ack = (sum(ack_delays) / len(ack_delays)) if ack_delays else 0.0
        max_ack = max(ack_delays) if ack_delays else 0.0

        print(
            f"Port {srv_port} ESP:{esp_port} | pkts={len(cp)} (ESP={len(esp_tx)}, PC={len(pc_tx)}) dur={t1-t0:.2f}s | "
            f"syn_synack={syn_to_synack_ms:.2f}ms hs_rtt={handshake_rtt_ms:.2f}ms | "
            f"WS(ESP={esp_ws},PC={pc_ws}) PC_win_min={min_pc_win} zero_win={zero_win} | "
            f"FIN={fins} RST={rsts} retrans={retrans} ooo={ooo} dup_ack={dup_acks} | "
            f"ack_delay(mean={mean_ack:.2f}ms,max={max_ack:.2f}ms) max_esp_gap={max_esp_gap_ms:.1f}ms"
        )


if __name__ == "__main__":
    main()
